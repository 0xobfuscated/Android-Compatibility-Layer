#include "GuestSyscall/GuestSyscall.hpp"

#include "Diagnostics/Diagnostics.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <linux/futex.h>
#include <mutex>
#include <sched.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>
#include <vector>

#include "Settings/Settings.hpp"

static constexpr uint64_t MAX_TRANSFER_BYTES = 1u << 20;

static bool TracingRequested()
{
    static const bool wanted = Settings::Tracing("syscall");

    return wanted;
}

static GuestSyscall::MemoryProtector memoryProtector = nullptr;
static void* memoryProtectorContext = nullptr;

void GuestSyscall::SetMemoryProtector(MemoryProtector protector, void* context)
{
    memoryProtector = protector;
    memoryProtectorContext = context;
}

static uint64_t ErrnoResult(long returned)
{
    if (returned >= 0) return (uint64_t)returned;
    return (uint64_t)(-(int64_t)errno);
}

static bool FutexTakesDeadline(uint32_t command)
{
    return command == FUTEX_WAIT || command == FUTEX_WAIT_BITSET || command == FUTEX_LOCK_PI || command == FUTEX_WAIT_REQUEUE_PI;
}

static GuestSyscall::Result FutexSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t address = registers.general[0];
    uint32_t operation = (uint32_t)registers.general[1];
    uint32_t expected = (uint32_t)registers.general[2];
    uint64_t fourth = registers.general[3];
    uint64_t secondAddress = registers.general[4];
    uint32_t third = (uint32_t)registers.general[5];

    uint32_t command = operation & FUTEX_CMD_MASK;

    struct timespec span;
    const void* deadline = nullptr;

    if (FutexTakesDeadline(command))
    {
        if (fourth != 0)
        {
            int64_t seconds = 0;
            int64_t nanoseconds = 0;

            if (!memory.Read(memory.context, (GuestState::GuestAddress)fourth, &seconds, sizeof(seconds)) ||
                !memory.Read(memory.context, (GuestState::GuestAddress)(fourth + 8), &nanoseconds, sizeof(nanoseconds)))
            {
                return GuestSyscall::Result::GuestMemoryFault;
            }

            span.tv_sec = (time_t)seconds;
            span.tv_nsec = (long)nanoseconds;
            deadline = &span;
        }
    }
    else
    {
        deadline = (const void*)(uintptr_t)fourth;
    }

    long returned = syscall(SYS_futex, (void*)(uintptr_t)address, (int)operation, expected, deadline,
                            (void*)(uintptr_t)secondAddress, third);

    registers.general[0] = ErrnoResult(returned);
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result GetRandomSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t address = registers.general[0];
    uint64_t length = registers.general[1];

    if (length > MAX_TRANSFER_BYTES) length = MAX_TRANSFER_BYTES;

    std::vector<uint8_t> buffer((size_t)length);
    long produced = syscall(SYS_getrandom, buffer.data(), (size_t)length, 0);

    if (produced < 0)
    {
        registers.general[0] = ErrnoResult(produced);
        return GuestSyscall::Result::Ok;
    }

    if (produced != 0 && !memory.Write(memory.context, (GuestState::GuestAddress)address, buffer.data(), (uint64_t)produced))
        return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = (uint64_t)produced;
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result WriteSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    int descriptor = (int)registers.general[0];
    uint64_t address = registers.general[1];
    uint64_t length = registers.general[2];

    if (length > MAX_TRANSFER_BYTES) length = MAX_TRANSFER_BYTES;

    std::vector<uint8_t> buffer((size_t)length);
    if (length != 0 && !memory.Read(memory.context, (GuestState::GuestAddress)address, buffer.data(), length))
        return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = ErrnoResult(write(descriptor, buffer.data(), (size_t)length));
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result ReadSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    int descriptor = (int)registers.general[0];
    uint64_t address = registers.general[1];
    uint64_t length = registers.general[2];

    if (length > MAX_TRANSFER_BYTES) length = MAX_TRANSFER_BYTES;

    std::vector<uint8_t> buffer((size_t)length);
    long returned = read(descriptor, buffer.data(), (size_t)length);

    if (returned > 0 && !memory.Write(memory.context, (GuestState::GuestAddress)address, buffer.data(), (uint64_t)returned))
        return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = ErrnoResult(returned);
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result ClockGetTimeSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    clockid_t clock = (clockid_t)registers.general[0];
    uint64_t address = registers.general[1];

    struct timespec value = {};
    if (clock_gettime(clock, &value) != 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)errno);
        return GuestSyscall::Result::Ok;
    }

    uint64_t packed[2] = {(uint64_t)value.tv_sec, (uint64_t)value.tv_nsec};
    if (!memory.Write(memory.context, (GuestState::GuestAddress)address, packed, sizeof(packed))) return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = 0;
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result ClockNanosleepSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    struct timespec wanted = {};
    struct timespec remaining = {};
    if (!memory.Read(memory.context, (GuestState::GuestAddress)registers.general[2], &wanted, sizeof(wanted)))
    {
        registers.general[0] = (uint64_t)(-(int64_t)EFAULT);
        return GuestSyscall::Result::Ok;
    }

    clockid_t clock = (clockid_t)registers.general[0];
    int flags = (int)registers.general[1];
    uint64_t remainingAddress = registers.general[3];

    long returned = syscall(SYS_clock_nanosleep, clock, flags, &wanted, &remaining);
    registers.general[0] = ErrnoResult(returned);

    bool interrupted = returned < 0 && errno == EINTR && (flags & TIMER_ABSTIME) == 0;
    if (interrupted && remainingAddress != 0 &&
        !memory.Write(memory.context, (GuestState::GuestAddress)remainingAddress, &remaining, sizeof(remaining)))
    {
        registers.general[0] = (uint64_t)(-(int64_t)EFAULT);
    }

    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result GetTimeOfDaySyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t address = registers.general[0];

    struct timeval value = {};
    if (gettimeofday(&value, nullptr) != 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)errno);
        return GuestSyscall::Result::Ok;
    }

    if (address != 0)
    {
        uint64_t packed[2] = {(uint64_t)value.tv_sec, (uint64_t)value.tv_usec};
        if (!memory.Write(memory.context, (GuestState::GuestAddress)address, packed, sizeof(packed)))
            return GuestSyscall::Result::GuestMemoryFault;
    }

    registers.general[0] = 0;
    return GuestSyscall::Result::Ok;
}

static constexpr unsigned SYNTHETIC_CPU_COUNT = 8;

static GuestSyscall::Result GetCpuSyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    int processor = sched_getcpu();
    uint32_t reported = processor < 0 ? 0 : (uint32_t)processor % SYNTHETIC_CPU_COUNT;
    uint32_t node = 0;

    if (registers.general[0] != 0 &&
        !memory.Write(memory.context, (GuestState::GuestAddress)registers.general[0], &reported, sizeof(reported)))
        return GuestSyscall::Result::GuestMemoryFault;

    if (registers.general[1] != 0 && !memory.Write(memory.context, (GuestState::GuestAddress)registers.general[1], &node, sizeof(node)))
        return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = 0;
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result AffinitySyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t requested = registers.general[1];
    uint64_t destination = registers.general[2];

    cpu_set_t allowed;
    CPU_ZERO(&allowed);

    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)errno);
        return GuestSyscall::Result::Ok;
    }

    uint64_t copied = requested < sizeof(allowed) ? requested : sizeof(allowed);
    if (copied == 0 || destination == 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)EINVAL);
        return GuestSyscall::Result::Ok;
    }

    if (!memory.Write(memory.context, (GuestState::GuestAddress)destination, &allowed, copied))
        return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = copied;
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result SetAffinitySyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t requested = registers.general[1];
    uint64_t source = registers.general[2];

    cpu_set_t wanted;
    CPU_ZERO(&wanted);

    uint64_t copied = requested < sizeof(wanted) ? requested : sizeof(wanted);
    if (copied == 0 || source == 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)EINVAL);
        return GuestSyscall::Result::Ok;
    }

    if (!memory.Read(memory.context, (GuestState::GuestAddress)source, &wanted, copied)) return GuestSyscall::Result::GuestMemoryFault;

    registers.general[0] = ErrnoResult(sched_setaffinity(0, sizeof(wanted), &wanted));
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result ProtectMemorySyscall(GuestState::Registers& registers)
{
    if (!memoryProtector)
    {
        registers.general[0] = 0;
        return GuestSyscall::Result::Ok;
    }

    int changed = memoryProtector(memoryProtectorContext, registers.general[0], registers.general[1], (int32_t)registers.general[2]);
    registers.general[0] = ErrnoResult(changed);
    return GuestSyscall::Result::Ok;
}

static bool CopyWhatTheKernelCanRead(uint64_t source, void* destination, size_t length)
{
    static std::mutex scratchMutex;
    static int scratch = memfd_create("probe", MFD_CLOEXEC);

    std::lock_guard<std::mutex> guard(scratchMutex);
    if (pwrite(scratch, (const void*)(uintptr_t)source, length, 0) != (ssize_t)length)
    {
        return false;
    }

    return pread(scratch, destination, length, 0) == (ssize_t)length;
}

static GuestSyscall::Result ReadOwnMemorySyscall(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t localCount = registers.general[2];
    uint64_t remoteCount = registers.general[4];

    if ((pid_t)registers.general[0] != getpid())
    {
        registers.general[0] = (uint64_t)(-(int64_t)EPERM);
        return GuestSyscall::Result::Ok;
    }
    if (localCount > IOV_MAX || remoteCount > IOV_MAX || registers.general[5] != 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)EINVAL);
        return GuestSyscall::Result::Ok;
    }

    std::vector<struct iovec> local(localCount);
    std::vector<struct iovec> remote(remoteCount);
    if (!memory.Read(memory.context, (GuestState::GuestAddress)registers.general[1], local.data(), localCount * sizeof(struct iovec)) ||
        !memory.Read(memory.context, (GuestState::GuestAddress)registers.general[3], remote.data(), remoteCount * sizeof(struct iovec)))
    {
        registers.general[0] = (uint64_t)(-(int64_t)EFAULT);
        return GuestSyscall::Result::Ok;
    }

    uint64_t total = 0;
    size_t into = 0;
    uint64_t intoOffset = 0;
    bool faulted = false;
    for (const struct iovec& source : remote)
    {
        uint64_t offset = 0;
        while (!faulted && offset < source.iov_len && into < local.size())
        {
            uint8_t chunk[4096];
            uint64_t amount = std::min<uint64_t>({sizeof(chunk), source.iov_len - offset, local[into].iov_len - intoOffset});
            uint64_t from = (uint64_t)(uintptr_t)source.iov_base + offset;
            uint64_t to = (uint64_t)(uintptr_t)local[into].iov_base + intoOffset;

            if (!CopyWhatTheKernelCanRead(from, chunk, amount) || !memory.Write(memory.context, (GuestState::GuestAddress)to, chunk, amount))
            {
                faulted = true;
                break;
            }

            offset += amount;
            intoOffset += amount;
            total += amount;
            if (intoOffset == local[into].iov_len)
            {
                into += 1;
                intoOffset = 0;
            }
        }
    }

    if (faulted && total == 0)
    {
        registers.general[0] = (uint64_t)(-(int64_t)EFAULT);
        return GuestSyscall::Result::Ok;
    }

    registers.general[0] = total;
    return GuestSyscall::Result::Ok;
}

static GuestSyscall::Result ProcessControlSyscall(GuestState::Registers& registers)
{
    int option = (int)registers.general[0];
    if (option == PR_SET_SECCOMP || option == PR_SET_SYSCALL_USER_DISPATCH)
    {
        registers.general[0] = (uint64_t)(-(int64_t)EPERM);
        return GuestSyscall::Result::Ok;
    }

    int returned = prctl(option, (unsigned long)registers.general[1], (unsigned long)registers.general[2],
                         (unsigned long)registers.general[3], (unsigned long)registers.general[4]);
    registers.general[0] = ErrnoResult(returned);
    return GuestSyscall::Result::Ok;
}

static std::atomic<GuestSyscall::SystemCallHandler> systemCallHandler{nullptr};

void GuestSyscall::SetSystemCallHandler(SystemCallHandler handler)
{
    systemCallHandler.store(handler);
}

GuestSyscall::Result GuestSyscall::Dispatch(GuestState::Registers& registers, const GuestState::MemoryAccessor& memory, Statistics& statistics)
{
    if (!memory.Read || !memory.Write) return Result::GuestMemoryFault;

    std::atomic_ref<uint64_t>(statistics.dispatched).fetch_add(1, std::memory_order_relaxed);
    uint32_t number = (uint32_t)registers.general[8];

    if (TracingRequested())
    {
        fprintf(stderr, "[syscall %d] %u(%016llx, %016llx, %016llx, %016llx) from %016llx\n", (int)gettid(), number,
                (unsigned long long)registers.general[0], (unsigned long long)registers.general[1],
                (unsigned long long)registers.general[2], (unsigned long long)registers.general[3],
                (unsigned long long)registers.general[30]);
    }

    switch (number)
    {
        case SYSCALL_GET_THREAD_ID: registers.general[0] = (uint64_t)gettid(); return Result::Ok;
        case SYSCALL_GET_PROCESS_ID: registers.general[0] = (uint64_t)getpid(); return Result::Ok;
        case SYSCALL_GET_USER_ID: registers.general[0] = (uint64_t)getuid(); return Result::Ok;
        case SYSCALL_YIELD: registers.general[0] = ErrnoResult(sched_yield()); return Result::Ok;
        case SYSCALL_EXIT_GROUP:
            fprintf(stderr, "[guestsyscall] the guest called exit_group(%d)\n", (int)registers.general[0]);
            return Result::ProcessExit;
        case SYSCALL_ADVISE_MEMORY: registers.general[0] = 0; return Result::Ok;
        case SYSCALL_WRITE: return WriteSyscall(registers, memory);
        case SYSCALL_READ: return ReadSyscall(registers, memory);
        case SYSCALL_CLOCK_GET_TIME: return ClockGetTimeSyscall(registers, memory);
        case SYSCALL_CLOCK_NANOSLEEP:
            return ClockNanosleepSyscall(registers, memory);
        case SYSCALL_GET_TIME_OF_DAY: return GetTimeOfDaySyscall(registers, memory);
        case SYSCALL_FUTEX: return FutexSyscall(registers, memory);
        case SYSCALL_GET_RANDOM: return GetRandomSyscall(registers, memory);
        case SYSCALL_PROTECT_MEMORY: return ProtectMemorySyscall(registers);
        case SYSCALL_SCHED_GET_AFFINITY: return AffinitySyscall(registers, memory);
        case SYSCALL_SCHED_SET_AFFINITY: return SetAffinitySyscall(registers, memory);
        case SYSCALL_TRUNCATE_DESCRIPTOR:
            registers.general[0] = ErrnoResult(ftruncate((int)registers.general[0], (off_t)registers.general[1]));
            return Result::Ok;
        case SYSCALL_ALLOCATE_FILE_SPACE:
            registers.general[0] = ErrnoResult(fallocate((int)registers.general[0], (int)registers.general[1], (off_t)registers.general[2],
                                                         (off_t)registers.general[3]));
            return Result::Ok;
        case SYSCALL_SYNCHRONIZE_DESCRIPTOR: registers.general[0] = ErrnoResult(fsync((int)registers.general[0])); return Result::Ok;
        case SYSCALL_SYNCHRONIZE_DESCRIPTOR_DATA: registers.general[0] = ErrnoResult(fdatasync((int)registers.general[0])); return Result::Ok;
        case SYSCALL_GET_CPU: return GetCpuSyscall(registers, memory);
        case SYSCALL_PROCESS_CONTROL:
            return ProcessControlSyscall(registers);
        case SYSCALL_GET_PARENT_PROCESS_ID: registers.general[0] = (uint64_t)getppid(); return Result::Ok;
        case SYSCALL_GET_EFFECTIVE_USER_ID: registers.general[0] = (uint64_t)geteuid(); return Result::Ok;
        case SYSCALL_GET_GROUP_ID: registers.general[0] = (uint64_t)getgid(); return Result::Ok;
        case SYSCALL_GET_EFFECTIVE_GROUP_ID: registers.general[0] = (uint64_t)getegid(); return Result::Ok;
        case SYSCALL_READ_OTHER_PROCESS:
            return ReadOwnMemorySyscall(registers, memory);
        case SYSCALL_WRITE_OTHER_PROCESS: registers.general[0] = (uint64_t)(-(int64_t)EPERM); return Result::Ok;
        default: break;
    }

    SystemCallHandler handler = systemCallHandler.load();
    if (handler && handler(number, registers))
    {
        return Result::Ok;
    }

    std::atomic_ref<uint64_t>(statistics.unimplemented).fetch_add(1, std::memory_order_relaxed);

    static std::atomic<uint64_t> announced[4] = {};
    bool seen = false;
    for (std::atomic<uint64_t>& slot : announced)
    {
        uint64_t held = slot.load(std::memory_order_relaxed);
        if (held == (uint64_t)number + 1)
        {
            seen = true;
            break;
        }

        if (held != 0) continue;

        uint64_t empty = 0;
        if (slot.compare_exchange_strong(empty, (uint64_t)number + 1, std::memory_order_relaxed)) break;
    }

    char described[48];
    snprintf(described, sizeof(described), "syscall %u", number);
    Diagnostics::NoteGap(Diagnostics::Gap::Syscall, described);

    if (!seen)
    {
        fprintf(stderr, "[guestsyscall] the guest made syscall %u, which is not implemented; it was told ENOSYS\n", number);
        fflush(stderr);
    }

    registers.general[0] = (uint64_t)(-(int64_t)ENOSYS);
    return Result::Unimplemented;
}

const char* GuestSyscall::SyscallName(uint32_t number)
{
    switch (number)
    {
        case SYSCALL_GET_THREAD_ID: return "gettid";
        case SYSCALL_GET_PROCESS_ID: return "getpid";
        case SYSCALL_GET_USER_ID: return "getuid";
        case SYSCALL_WRITE: return "write";
        case SYSCALL_READ: return "read";
        case SYSCALL_CLOCK_GET_TIME: return "clock_gettime";
        case SYSCALL_CLOCK_NANOSLEEP:
            return "clock_nanosleep";
        case SYSCALL_GET_TIME_OF_DAY: return "gettimeofday";
        case SYSCALL_EXIT_GROUP: return "exit_group";
        case SYSCALL_ADVISE_MEMORY: return "madvise";
        case SYSCALL_YIELD: return "sched_yield";
        case SYSCALL_TRUNCATE_DESCRIPTOR: return "ftruncate";
        case SYSCALL_ALLOCATE_FILE_SPACE: return "fallocate";
        case SYSCALL_SYNCHRONIZE_DESCRIPTOR: return "fsync";
        case SYSCALL_SYNCHRONIZE_DESCRIPTOR_DATA: return "fdatasync";
        case SYSCALL_GET_CPU: return "getcpu";
        case SYSCALL_PROCESS_CONTROL:
            return "prctl";
        case SYSCALL_GET_PARENT_PROCESS_ID: return "getppid";
        case SYSCALL_GET_EFFECTIVE_USER_ID: return "geteuid";
        case SYSCALL_GET_GROUP_ID: return "getgid";
        case SYSCALL_GET_EFFECTIVE_GROUP_ID: return "getegid";
        case SYSCALL_READ_OTHER_PROCESS: return "process_vm_readv";
        case SYSCALL_WRITE_OTHER_PROCESS: return "process_vm_writev";
        default: break;
    }

    return "unknown";
}

const char* GuestSyscall::ResultName(Result result)
{
    switch (result)
    {
        case Result::Ok: return "Ok";
        case Result::ProcessExit: return "ProcessExit";
        case Result::Unimplemented: return "Unimplemented";
        case Result::GuestMemoryFault: return "GuestMemoryFault";
    }

    return "Unknown";
}
