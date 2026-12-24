#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <ifaddrs.h>
#include <malloc.h>
#include <netinet/in.h>
#include <netpacket/packet.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

#include "GuestLibc/GuestLibc.hpp"
#include "GuestLibc/HostBridge.hpp"
#include "GuestSyscall/GuestSyscall.hpp"
#include "Platform/DeviceIdentity.hpp"
#include "Settings/Settings.hpp"

static int failures = 0;

static void Expect(bool condition, const char* label)
{
    if (condition)
    {
        printf("PASS %s\n", label);
        return;
    }

    printf("FAIL %s\n", label);
    failures += 1;
}

static constexpr const char* DEVICE_FINGERPRINT = "samsung/dm2qxxx/dm2q:14/UP1A.231005.007/S916BXXS6CXI4:user/release-keys";

static std::string Separators(const std::string& text)
{
    std::string shape;
    for (char letter : text)
    {
        if (letter == '/' || letter == ':') shape += letter;
    }

    return shape;
}

static void CheckDeviceIdentity()
{
    std::string fingerprint = Platform::BUILD_FINGERPRINT;

    Expect(fingerprint.find(' ') == std::string::npos, "the fingerprint carries no spaces");

    Expect(Separators(fingerprint) == Separators(DEVICE_FINGERPRINT),
           "the fingerprint separates its parts exactly as a real device does");

    std::string expected = std::string(Platform::DEVICE_BRAND) + "/" + Platform::DEVICE_PRODUCT + "/" + Platform::DEVICE_NAME + ":" +
                           Platform::DECLARED_RELEASE + "/" + Platform::BUILD_IDENTIFIER + "/" + Platform::BUILD_INCREMENTAL + ":" +
                           Platform::BUILD_TYPE + "/" + Platform::BUILD_TAGS;

    Expect(fingerprint == expected, "the fingerprint is built from the same parts it reports separately");

    Expect(std::string(Platform::DEVICE_BRAND).find("acl") != std::string::npos, "the brand is this runtime, not a real vendor");
    Expect(std::string(Platform::BUILD_TAGS) == "release-keys", "the build is tagged the way a shipped device is");
    Expect(std::string(Platform::BUILD_TYPE) == "user", "the build type is the one a shipped device reports");

    std::string patch = Platform::SECURITY_PATCH;
    bool dated = patch.size() == 10 && patch[4] == '-' && patch[7] == '-';
    Expect(dated, "the security patch level is a full date, which is the only form that parses");

    std::string identifier = Platform::BUILD_IDENTIFIER;
    Expect(identifier.find('.') != std::string::npos && identifier.find(' ') == std::string::npos,
           "the build identifier is dotted and unspaced, as the platform writes it");
}

static void CheckAndroidTree()
{
    char directoryTemplate[] = "/tmp/acl-tree-XXXXXX";
    const char* base = mkdtemp(directoryTemplate);
    if (!base)
    {
        printf("FAIL the android tree needs a work directory\n");
        failures += 1;
        return;
    }

    std::string data = std::string(base) + "/data";
    std::string external = std::string(base) + "/external";
    mkdir(data.c_str(), 0755);
    mkdir(external.c_str(), 0755);

    HostBridge::MapAndroidTree(data.c_str(), external.c_str(), "/usr/share", "com.example.probe", data.c_str());

    int written = HostBridge::OpenFile("/data/data/com.example.probe/saved.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    Expect(written >= 0, "the guest can create a file under its android data directory");
    if (written >= 0) close(written);

    struct stat details;
    Expect(stat((data + "/saved.txt").c_str(), &details) == 0, "the file landed in the host directory behind it");

    Expect(HostBridge::CheckAccess("/data/user/0/com.example.probe/saved.txt", F_OK) == 0,
           "the same file is reachable through the other android name for it");

    unsigned char described[512];
    Expect(HostBridge::DescribePath("/sdcard", described) == 0, "external storage resolves rather than reading as absent");

    Expect(HostBridge::OpenFile("/data/data/com.other.app/saved.txt", O_RDONLY, 0) < 0,
           "another package's data directory does not resolve");

    Expect(HostBridge::CheckAccess("/system/fonts/saved.txt", F_OK) == 0, "the android font folder is served from the font directory");

    int fontList = HostBridge::OpenFile("/system/etc/fonts.xml", O_RDONLY, 0);
    Expect(fontList >= 0, "native code finds an android font list");
    if (fontList >= 0)
    {
        close(fontList);
    }

    HostBridge::MapLibraryDirectory("/data/app/com.example.probe/lib/arm64", data);
    Expect(HostBridge::CheckAccess("/data/app/com.example.probe/lib/arm64/saved.txt", F_OK) == 0,
           "a library opens through its installed android path");
    Expect(HostBridge::AndroidLibraryPath(data + "/libprobe.so") == "/data/app/com.example.probe/lib/arm64/libprobe.so",
           "a loaded library is reported under its installed android path");
    Expect(HostBridge::AndroidLibraryPath("/system/lib64/libc.so") == "/system/lib64/libc.so",
           "a platform library keeps its own path");

    HostBridge::RemovePath("/data/data/com.example.probe/saved.txt");
    Expect(stat((data + "/saved.txt").c_str(), &details) != 0, "removing through the android name removed the host file");

    HostBridge::SetProgramName("/data/app/com.example.probe");
    Expect(strcmp(HostBridge::ProgramName(), "com.example.probe") == 0, "the program name is kept without its directory");

    HostBridge::MapAndroidTree("", "", "", "");
    Expect(HostBridge::OpenFile("/data/data/com.example.probe/saved.txt", O_RDONLY, 0) < 0,
           "with no tree mapped the android path is not invented");

    rmdir(data.c_str());
    rmdir(external.c_str());
    rmdir(base);
}

static void ExpectPlan(const char* format, int conversions, int integers, int floats, const char* label)
{
    GuestLibc::FormatPlan plan;
    GuestLibc::Result parsed = GuestLibc::ParseFormat(format, plan);

    if (parsed != GuestLibc::Result::Ok)
    {
        printf("FAIL %s: ParseFormat returned %s\n", label, GuestLibc::ResultName(parsed));
        failures += 1;
        return;
    }

    if (plan.conversionCount != conversions || plan.integerCount != integers || plan.floatCount != floats)
    {
        printf("FAIL %s: expected %d conversions (%d integer, %d float), got %d (%d integer, %d float)\n", label, conversions, integers,
               floats, plan.conversionCount, plan.integerCount, plan.floatCount);
        failures += 1;
        return;
    }

    printf("PASS %s\n", label);
}

static void ExpectClasses(const char* format, const GuestLibc::ConversionClass* expected, int count, const char* label)
{
    GuestLibc::FormatPlan plan;
    GuestLibc::Result parsed = GuestLibc::ParseFormat(format, plan);

    if (parsed != GuestLibc::Result::Ok || plan.conversionCount != count)
    {
        printf("FAIL %s: ParseFormat returned %s with %d conversions\n", label, GuestLibc::ResultName(parsed), plan.conversionCount);
        failures += 1;
        return;
    }

    for (int index = 0; index < count; ++index)
    {
        if (plan.conversions[index] == expected[index]) continue;

        printf("FAIL %s: conversion %d is %s, expected %s\n", label, index, GuestLibc::ConversionClassName(plan.conversions[index]),
               GuestLibc::ConversionClassName(expected[index]));
        failures += 1;
        return;
    }

    printf("PASS %s\n", label);
}

static void ExpectRejected(const char* format, GuestLibc::Result expected, const char* label)
{
    GuestLibc::FormatPlan plan;
    GuestLibc::Result parsed = GuestLibc::ParseFormat(format, plan);

    if (parsed == expected)
    {
        printf("PASS %s -> %s\n", label, GuestLibc::ResultName(parsed));
        return;
    }

    printf("FAIL %s: expected %s, got %s\n", label, GuestLibc::ResultName(expected), GuestLibc::ResultName(parsed));
    failures += 1;
}

static constexpr int32_t GUEST_OPEN_DIRECTORY = 0x4000;
static constexpr int32_t GUEST_OPEN_NO_FOLLOW = 0x8000;
static constexpr int32_t GUEST_CLASS_NOT_A_NUMBER = 0x02;
static constexpr int32_t GUEST_CLASS_ZERO = 0x10;

struct GuestPollEvent
{
    uint32_t events;
    uint32_t padding;
    uint64_t data;
};

static void CheckOpenFlags()
{
    int32_t guest = GUEST_OPEN_DIRECTORY | GUEST_OPEN_NO_FOLLOW | O_RDONLY | O_CLOEXEC;
    int32_t host = HostBridge::TranslateOpenFlagsToHost(guest);

    Expect((host & O_DIRECTORY) != 0, "the guest's O_DIRECTORY reaches the host as O_DIRECTORY");
    Expect((host & O_NOFOLLOW) != 0, "the guest's O_NOFOLLOW reaches the host as O_NOFOLLOW");
    Expect((host & O_DIRECT) == 0, "the guest's O_DIRECTORY is not mistaken for the host's O_DIRECT");
    Expect((host & O_CLOEXEC) != 0, "flags both ABIs share pass through unchanged");
    Expect(HostBridge::TranslateOpenFlagsToGuest(host) == guest, "flags read back by F_GETFL use the guest's numbering");

    char directoryTemplate[] = "/tmp/acl-flags-XXXXXX";
    const char* base = mkdtemp(directoryTemplate);
    if (!base)
    {
        printf("FAIL the open flag check needs a work directory\n");
        failures += 1;
        return;
    }

    int descriptor = HostBridge::OpenFile(base, GUEST_OPEN_DIRECTORY | O_RDONLY, 0);
    Expect(descriptor >= 0, "a guest can open a directory with its own O_DIRECTORY value");
    if (descriptor >= 0) close(descriptor);

    void* directory = HostBridge::OpenDirectory(base);
    Expect(directory && HostBridge::DirectoryDescriptor(directory) >= 0, "dirfd returns the directory's descriptor");
    if (directory)
    {
        HostBridge::CloseDirectory(directory);
    }

    rmdir(base);
}

static void CheckEventPoll()
{
    int poll = HostBridge::CreateEventPoll(O_CLOEXEC);
    int event = HostBridge::CreateEventDescriptor(1, 0);

    Expect(poll >= 0 && event >= 0, "an event poll and an event descriptor can be created");
    if (poll < 0 || event < 0) return;

    GuestPollEvent wanted{};
    wanted.events = 0x001;
    wanted.data = 0x1122334455667788ull;

    Expect(HostBridge::ControlEventPoll(poll, 1, event, &wanted) == 0, "a descriptor is added with the guest's event layout");

    GuestPollEvent delivered[2]{};
    int produced = HostBridge::WaitEventPoll(poll, delivered, 2, 0);

    Expect(produced == 1, "the ready descriptor is reported once");
    Expect(delivered[0].data == wanted.data, "the user data comes back at the guest's 8 byte offset, not the host's packed one");

    close(event);
    close(poll);
}

static void CheckSystemDescription()
{
    char described[6 * 65] = {};
    Expect(HostBridge::DescribeSystem(described) == 0, "uname succeeds");
    Expect(strcmp(described + 4 * 65, "aarch64") == 0, "uname reports the guest's machine, not the host's");

    char name[64] = {};
    Expect(HostBridge::HostName(name, sizeof(name)) == 0 && strcmp(name, "localhost") == 0, "the host name does not leak the host's");
    Expect(HostBridge::HostName(name, 4) != 0, "a host name buffer that is too small is refused");
}

static void CheckClassification()
{
    Expect(HostBridge::ClassifyDouble(0.0) == GUEST_CLASS_ZERO, "zero classifies with bionic's FP_ZERO value");
    Expect(HostBridge::ClassifyNarrow(__builtin_nanf("")) == GUEST_CLASS_NOT_A_NUMBER, "NaN classifies with bionic's FP_NAN value");
    Expect(HostBridge::IsInfinite(-__builtin_inf()) == -1, "negative infinity reports its sign");
}

static std::string FakeGuestMaps(void* context)
{
    return "70000000-70001000 r-xp 00000000 00:00 0 " + *(const std::string*)context + "\n";
}

static void CheckGuestMaps(const std::string& libraryPath)
{
    HostBridge::SetMapsProvider(&FakeGuestMaps, (void*)&libraryPath);

    FILE* stream = (FILE*)HostBridge::OpenStream("/proc/self/maps", "r");
    char line[128]{};
    Expect(stream && fgets(line, sizeof(line), stream) && strstr(line, libraryPath.c_str()), "maps streams describe guest libraries");
    if (stream)
    {
        HostBridge::CloseStream(stream);
    }

    int descriptor = HostBridge::OpenFile("/proc/self/maps", O_RDONLY, 0);
    memset(line, 0, sizeof(line));
    Expect(descriptor >= 0 && read(descriptor, line, sizeof(line) - 1) > 0 && strstr(line, libraryPath.c_str()),
           "maps descriptors describe guest libraries");
    if (descriptor >= 0)
    {
        close(descriptor);
    }

    HostBridge::SetMapsProvider(nullptr, nullptr);

    HostBridge::SetAuxiliaryVectorProvider(&FakeGuestMaps, (void*)&libraryPath);
    int vector = HostBridge::OpenFile("/proc/self/auxv", O_RDONLY, 0);
    memset(line, 0, sizeof(line));
    Expect(vector >= 0 && read(vector, line, sizeof(line) - 1) > 0 && strstr(line, libraryPath.c_str()),
           "the auxiliary vector file is the guest's, not the host's");
    if (vector >= 0)
    {
        close(vector);
    }

    HostBridge::SetAuxiliaryVectorProvider(nullptr, nullptr);
}

struct AndroidAddressInfo
{
    int flags;
    int family;
    int type;
    int protocol;
    uint32_t length;
    char* canonical;
    sockaddr* address;
    AndroidAddressInfo* next;
};

static_assert(offsetof(AndroidAddressInfo, address) == 32);

static constexpr int ANDROID_AI_NUMERICHOST_NUMERICSERV = 12;

static uint64_t CallGuest(GuestRuntime::Instance& instance, const char* name, std::initializer_list<uint64_t> arguments)
{
    GuestState::GuestAddress stub{};
    GuestState::Registers registers{};
    int index = 0;
    for (uint64_t argument : arguments)
    {
        registers.general[index] = argument;
        index++;
    }

    AbiBridge::Registry& registry = GuestRuntime::BridgeRegistry(instance);
    Expect(AbiBridge::LookupGuestStub(registry, name, stub) == AbiBridge::Result::Ok, "network symbol resolves");
    Expect(AbiBridge::CallHostFromGuest(registry, stub, registers, GuestRuntime::Memory(instance)) == AbiBridge::Result::Ok,
           "network guest call succeeds");
    return registers.general[0];
}

static void CheckLoopbackConnection(GuestRuntime::Instance& instance, int guest)
{
    int server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t length = sizeof(address);
    bool listening = bind(server, (sockaddr*)&address, sizeof(address)) == 0 && listen(server, 1) == 0 &&
                     getsockname(server, (sockaddr*)&address, &length) == 0;
    Expect(guest >= 0 && listening, "loopback server and guest socket start");

    AndroidAddressInfo hints{};
    hints.flags = ANDROID_AI_NUMERICHOST_NUMERICSERV;
    hints.family = AF_INET;
    hints.type = SOCK_STREAM;
    std::string service = std::to_string(ntohs(address.sin_port));
    AndroidAddressInfo* resolved = nullptr;
    uint64_t status = CallGuest(instance, "getaddrinfo", {(uint64_t)"127.0.0.1", (uint64_t)service.c_str(), (uint64_t)&hints, (uint64_t)&resolved});
    Expect(status == 0 && resolved && resolved->address && resolved->flags == hints.flags, "getaddrinfo returns Android pointer layout and flags");

    if (resolved && guest >= 0 && listening)
    {
        Expect(CallGuest(instance, "connect", {(uint64_t)guest, (uint64_t)resolved->address, resolved->length}) == 0,
               "guest connects to loopback TCP server");
        fcntl(server, F_SETFL, O_NONBLOCK);
        int peer = accept(server, nullptr, nullptr);
        timeval timeout{2, 0};
        setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(guest, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        char received[4]{};
        Expect(CallGuest(instance, "send", {(uint64_t)guest, (uint64_t)"ping", 4, 0}) == 4 && recv(peer, received, 4, MSG_WAITALL) == 4 &&
                   memcmp(received, "ping", 4) == 0,
               "guest sends data to server");
        send(peer, "pong", 4, 0);
        Expect(CallGuest(instance, "recv", {(uint64_t)guest, (uint64_t)received, 4, MSG_WAITALL}) == 4 && memcmp(received, "pong", 4) == 0,
               "guest receives server response");

        close(peer);
        CallGuest(instance, "freeaddrinfo", {(uint64_t)resolved});
    }

    if (guest >= 0)
    {
        close(guest);
    }
    close(server);
}

static void CheckNetworking(bool enabled)
{
    if (enabled)
    {
        Settings::Set("network", "1");
    }
    else
    {
        Settings::Set("network", "0");
    }

    GuestRuntime::Instance instance;
    Expect(GuestRuntime::Create({}, instance) == GuestRuntime::Result::Ok, "network test runtime starts");
    Expect(GuestLibc::RegisterAll(instance) == GuestLibc::Result::Ok, "network libc registers");

    int guest = (int)CallGuest(instance, "socket", {AF_INET, SOCK_STREAM, 0});
    char interfaceName[16]{};
    uint64_t interfaceIndex = CallGuest(instance, "if_nametoindex", {(uint64_t)"lo"});
    Expect(interfaceIndex && CallGuest(instance, "if_indextoname", {interfaceIndex, (uint64_t)interfaceName}) == (uint64_t)interfaceName &&
               strcmp(interfaceName, "lo") == 0,
           "network interface index converts back to its name");

    ifaddrs* interfaces = nullptr;
    Expect(CallGuest(instance, "getifaddrs", {(uint64_t)&interfaces}) == 0 && interfaces, "getifaddrs lists the interfaces");
    bool hidden = true;
    for (ifaddrs* item = interfaces; item; item = item->ifa_next)
    {
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_PACKET)
        {
            continue;
        }

        for (unsigned char byte : ((sockaddr_ll*)item->ifa_addr)->sll_addr)
        {
            hidden = hidden && byte == 0;
        }
    }
    Expect(hidden, "getifaddrs does not reveal hardware addresses");
    CallGuest(instance, "freeifaddrs", {(uint64_t)interfaces});

    if (enabled)
    {
        CheckLoopbackConnection(instance, guest);
    }
    else
    {
        Expect(guest == -1, "sockets remain denied without --network");
    }

    char printed[16] = {};
    CallGuest(instance, "snprintf", {(uint64_t)(uintptr_t)printed, sizeof(printed), (uint64_t)(uintptr_t)"[%p]", 0});
    Expect(strcmp(printed, "[0x0]") == 0, "a null pointer prints as it does on Android");

    GuestRuntime::Destroy(instance);
    Settings::Unset("network");
}

static void CheckAllocationSteps()
{
    constexpr uint64_t wanted = 40;
    constexpr uint64_t step = 48;

    void* plain = HostBridge::AllocateBytes(wanted);
    void* zeroed = HostBridge::AllocateZeroed(5, 8);
    void* resized = HostBridge::ResizeAllocation(nullptr, wanted);
    void* aligned = HostBridge::AllocateAligned(16, wanted);

    for (void* block : {plain, zeroed, resized, aligned})
    {
        Expect(block && malloc_usable_size(block) >= step, "a block has room to the end of Android's 16-byte step");
        HostBridge::ReleaseAllocation(block);
    }

    Expect(!HostBridge::AllocateBytes(UINT64_MAX - 3), "a size near the limit is refused rather than wrapped to zero");
    Expect(!HostBridge::AllocateZeroed(UINT64_MAX / 2, 3), "an overflowing calloc is refused");
}

static void CheckRawFileCalls()
{
    GuestState::Registers registers{};
    registers.general[0] = (uint64_t)AT_FDCWD;
    registers.general[1] = (uint64_t)"/proc/cpuinfo";

    Expect(GuestLibc::ServeSystemCall(56, registers), "a raw openat is served");

    int descriptor = (int)registers.general[0];
    char content[32] = {};
    Expect(descriptor >= 0 && read(descriptor, content, sizeof(content) - 1) > 0, "a raw openat opens the file");
    Expect(HostBridge::ProcessorDescription().rfind(content, 0) == 0, "a raw openat sees the guest processor, not the host one");

    registers.general[0] = (uint64_t)descriptor;
    Expect(GuestLibc::ServeSystemCall(57, registers) && registers.general[0] == 0, "a raw close closes it");

    registers.general[0] = (uint64_t)AT_FDCWD;
    registers.general[1] = (uint64_t)"/no/such/file";
    registers.general[2] = 0;
    Expect(GuestLibc::ServeSystemCall(48, registers) && (int64_t)registers.general[0] == -ENOENT,
           "a failing raw call returns the negated error number");

    descriptor = HostBridge::OpenFileAt(AT_FDCWD, "/proc/cpuinfo", 0, 0);
    char direct[32] = {};
    Expect(descriptor >= 0 && read(descriptor, direct, sizeof(direct) - 1) > 0 && memcmp(direct, content, sizeof(direct)) == 0,
           "openat in libc substitutes the same system files");
    close(descriptor);

    Expect(!GuestLibc::ServeSystemCall(9999, registers), "an unknown system call is left alone");
}

static void CheckPollUntil()
{
    int descriptors[2] = {};
    if (pipe(descriptors) != 0)
    {
        Expect(false, "the ppoll check needs a pipe");
        return;
    }

    struct pollfd watched{};
    watched.fd = descriptors[0];
    watched.events = POLLIN;

    struct timespec immediate{};
    Expect(HostBridge::PollDescriptorsUntil(&watched, 1, &immediate, nullptr) == 0,
           "ppoll with an elapsed timeout reports nothing rather than blocking");

    struct timespec brief{};
    brief.tv_nsec = 1000000;
    Expect(HostBridge::PollDescriptorsUntil(&watched, 1, &brief, nullptr) == 0,
           "ppoll waits out a sub-second timeout and then reports nothing");

    char byte = 'x';
    Expect(write(descriptors[1], &byte, 1) == 1, "a byte can be put on the pipe");

    struct timespec patient{};
    patient.tv_sec = 1;
    watched.revents = 0;
    Expect(HostBridge::PollDescriptorsUntil(&watched, 1, &patient, nullptr) == 1 && (watched.revents & POLLIN) != 0,
           "ppoll waits up to its timespec for a ready descriptor");

    watched.revents = 0;
    Expect(HostBridge::PollDescriptorsUntil(&watched, 1, nullptr, nullptr) == 1,
           "ppoll with no timeout still returns as soon as a descriptor is ready");

    close(descriptors[0]);
    close(descriptors[1]);
}

static bool PlainRead(void*, GuestState::GuestAddress address, void* destination, uint64_t length)
{
    memcpy(destination, (const void*)(uintptr_t)address, length);
    return true;
}

static bool PlainWrite(void*, GuestState::GuestAddress address, const void* source, uint64_t length)
{
    memcpy((void*)(uintptr_t)address, source, length);
    return true;
}

static uint64_t CallSystem(GuestState::Registers& registers)
{
    GuestState::MemoryAccessor memory{};
    memory.Read = &PlainRead;
    memory.Write = &PlainWrite;

    GuestSyscall::Statistics statistics{};
    GuestSyscall::Dispatch(registers, memory, statistics);
    return registers.general[0];
}

static int64_t ReadThroughSystemCall(pid_t process, const void* from, void* to, size_t length)
{
    struct iovec local = {to, length};
    struct iovec remote = {(void*)from, length};
    GuestState::Registers registers{};
    registers.general[8] = GuestSyscall::SYSCALL_READ_OTHER_PROCESS;
    registers.general[0] = (uint64_t)process;
    registers.general[1] = (uint64_t)(uintptr_t)&local;
    registers.general[2] = 1;
    registers.general[3] = (uint64_t)(uintptr_t)&remote;
    registers.general[4] = 1;

    return (int64_t)CallSystem(registers);
}

static void CheckSleepingThroughSystemCall()
{
    struct timespec span = {0, 20000000};
    struct timespec before = {};
    struct timespec after = {};
    GuestState::Registers registers{};
    registers.general[8] = GuestSyscall::SYSCALL_CLOCK_NANOSLEEP;
    registers.general[0] = CLOCK_MONOTONIC;
    registers.general[2] = (uint64_t)(uintptr_t)&span;

    clock_gettime(CLOCK_MONOTONIC, &before);
    uint64_t result = CallSystem(registers);
    clock_gettime(CLOCK_MONOTONIC, &after);

    long waited = (after.tv_sec - before.tv_sec) * 1000000000L + (after.tv_nsec - before.tv_nsec);
    Expect(result == 0 && waited >= span.tv_nsec, "a sleep made by system call really waits");
}

static void CheckReadingOwnMemory()
{
    char source[8] = "guest";
    char copy[8] = {};
    Expect(ReadThroughSystemCall(getpid(), source, copy, sizeof(source)) == (int64_t)sizeof(source) && strcmp(copy, "guest") == 0,
           "a process can read its own memory");
    Expect(ReadThroughSystemCall(getpid(), (const void*)8, copy, sizeof(copy)) == -EFAULT, "an unmapped address is refused, not crashed on");
    Expect(ReadThroughSystemCall(getppid(), source, copy, sizeof(source)) == -EPERM, "another process stays unreadable");
}

int main()
{
    CheckReadingOwnMemory();
    CheckSleepingThroughSystemCall();
    ExpectPlan("", 0, 0, 0, "an empty format takes no arguments");
    ExpectPlan("no conversions here", 0, 0, 0, "a literal format takes no arguments");
    ExpectPlan("100%% done", 0, 0, 0, "a doubled percent is not a conversion");
    ExpectPlan("%d", 1, 1, 0, "%d is one integer");
    ExpectPlan("%s", 1, 1, 0, "%s passes a pointer in the integer sequence");
    ExpectPlan("%f", 1, 0, 1, "%f is one float");
    ExpectPlan("%.3f", 1, 0, 1, "a fixed precision consumes no argument");
    ExpectPlan("%-+ #0'12.5s", 1, 1, 0, "flags and a fixed width consume no arguments");
    ExpectPlan("%*d", 2, 2, 0, "a star width consumes an extra integer");

    ExpectPlan("%*.*f", 3, 2, 1, "a star width AND a star precision consume two integers");

    ExpectPlan("%ld %zu %ju", 3, 3, 0, "length modifiers stay in the integer sequence");
    ExpectPlan("%lf", 1, 0, 1, "%lf is still a double");
    ExpectPlan("%p", 1, 1, 0, "%p is a pointer");

    const GuestLibc::ConversionClass gateFormat[] = {GuestLibc::ConversionClass::String, GuestLibc::ConversionClass::Integer,
                                                     GuestLibc::ConversionClass::Double, GuestLibc::ConversionClass::String};
    ExpectClasses("guest: %s %d %.4f %s\n", gateFormat, 4, "the gate format classifies as string/integer/double/string");

    const GuestLibc::ConversionClass mixed[] = {GuestLibc::ConversionClass::Integer, GuestLibc::ConversionClass::Integer,
                                                GuestLibc::ConversionClass::Double, GuestLibc::ConversionClass::LongInteger};
    ExpectClasses("%*.*f%ld", mixed, 4, "the two star arguments precede the float they describe");

    const GuestLibc::ConversionClass logFormat[] = {GuestLibc::ConversionClass::String, GuestLibc::ConversionClass::Integer,
                                                    GuestLibc::ConversionClass::Integer, GuestLibc::ConversionClass::Integer,
                                                    GuestLibc::ConversionClass::Integer};
    ExpectClasses("%s %d %d %d %d", logFormat, 5, "__android_log_print's everyday shape classifies");

    ExpectRejected("%", GuestLibc::Result::BadFormat, "a trailing percent is rejected");
    ExpectRejected("%y", GuestLibc::Result::BadFormat, "an unknown conversion is rejected, not guessed");
    ExpectRejected("%Lf", GuestLibc::Result::BadFormat, "long double is rejected rather than mis-marshalled");
    ExpectRejected(nullptr, GuestLibc::Result::BadFormat, "a null format is rejected");

    std::string many;
    for (int index = 0; index < GuestLibc::MAX_FORMAT_ARGUMENTS + 4; ++index) many += "%d";
    ExpectRejected(many.c_str(), GuestLibc::Result::TooManyArguments, "more conversions than the plan can hold is refused, not truncated");

    CheckDeviceIdentity();
    CheckAndroidTree();
    CheckAllocationSteps();
    CheckOpenFlags();
    CheckPollUntil();
    CheckRawFileCalls();
    CheckEventPoll();
    CheckSystemDescription();
    CheckGuestMaps("/data/app/guest/lib/arm64/libexample.so");
    CheckClassification();
    CheckNetworking(false);
    CheckNetworking(true);

    printf("%s: %d checks failed\n", failures == 0 ? "guestlibc-unit PASSED" : "guestlibc-unit FAILED", failures);
    return failures == 0 ? 0 : 1;
}
