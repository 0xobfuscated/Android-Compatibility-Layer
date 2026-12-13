#include "NativeActivity/NativeActivity.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "AudioDevice/AudioDevice.hpp"
#include "Settings/Settings.hpp"

enum OpenSlInterface
{
    Object,
    Engine,
    Play,
    Queue,
    Volume,
    Configuration,
    InterfaceCount
};

static constexpr unsigned SLOTS_PER_INTERFACE = 16;
static constexpr uint64_t MAX_REQUESTED_INTERFACES = 64;
static constexpr uint64_t MAX_ENQUEUED_BYTES = 4 * 1024 * 1024;
static constexpr uint32_t MAX_QUEUED_BUFFERS = 64;

static constexpr uint32_t SL_RESULT_SUCCESS = 0;
static constexpr uint32_t SL_RESULT_PARAMETER_INVALID = 2;
static constexpr uint32_t SL_RESULT_RESOURCE_ERROR = 4;
static constexpr uint32_t SL_RESULT_BUFFER_INSUFFICIENT = 7;
static constexpr uint32_t SL_RESULT_FEATURE_UNSUPPORTED = 12;

static constexpr uint32_t SL_OBJECT_STATE_UNREALIZED = 1;
static constexpr uint32_t SL_OBJECT_STATE_REALIZED = 2;

static constexpr uint32_t SL_PLAYSTATE_STOPPED = 1;
static constexpr uint32_t SL_PLAYSTATE_PLAYING = 3;

static constexpr uint32_t SL_TIME_UNKNOWN = UINT32_MAX;
static constexpr int32_t SL_MILLIBEL_MIN = -9600;

static constexpr uint32_t SL_DATAFORMAT_PCM = 2;
static constexpr uint32_t SL_PCMSAMPLEFORMAT_FIXED_16 = 16;
static constexpr uint32_t SL_BYTEORDER_LITTLEENDIAN = 2;
static constexpr uint32_t SL_DATALOCATOR_BUFFERQUEUE = 6;
static constexpr uint32_t SL_DATALOCATOR_OUTPUTMIX = 4;
static constexpr uint32_t SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE = 0x800007BD;
static constexpr uint32_t MIN_MILLIHERTZ = 8000000;
static constexpr uint32_t MAX_MILLIHERTZ = 192000000;

struct OpenSlId
{
    uint32_t a;
    uint16_t b;
    uint16_t c;
    uint16_t d;
    uint8_t e[6];
};

static_assert(sizeof(OpenSlId) == 16);

static const OpenSlId INTERFACE_IDS[] = {
    {0x8d97c260, 0xddd4, 0x11db, 0x958f, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0xef0bd9c0, 0xddd7, 0x11db, 0xbf49, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0x2bc99cc0, 0xddd4, 0x11db, 0x8d99, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0x09e8ede0, 0xddde, 0x11db, 0xb4f6, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0x89f6a7e0, 0xbeac, 0x11df, 0x8b5c, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0x198e4940, 0xc5d7, 0x11df, 0xa2a6, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
    {0xc5657aa0, 0xdddb, 0x11db, 0x82f7, {0, 2, 0xa5, 0xd5, 0xc5, 0x1b}},
};

static const char* const INTERFACE_ID_NAMES[] = {"SL_IID_ENGINE",
                                                 "SL_IID_PLAY",
                                                 "SL_IID_BUFFERQUEUE",
                                                 "SL_IID_VOLUME",
                                                 "SL_IID_ANDROIDCONFIGURATION",
                                                 "SL_IID_ANDROIDSIMPLEBUFFERQUEUE",
                                                 "SL_IID_RECORD"};

static const int INTERFACE_FOR_ID[] = {Engine, Play, Queue, Volume, Configuration, Queue};

static const OpenSlId* interfaceIdPointers[std::size(INTERFACE_IDS)];
static std::array<std::array<uint64_t, SLOTS_PER_INTERFACE>, InterfaceCount> interfaceTables;

struct OpenSlObject
{
    std::array<uint64_t, InterfaceCount> interfaces{};
    bool engine = false;
    bool player = false;
    std::atomic<bool> realized{false};
    AudioDevice::Format format;
    AudioDevice::Stream* device = nullptr;
    std::mutex mutex;
    std::deque<std::vector<uint8_t>> buffers;
    size_t offset = 0;
    uint32_t capacity = 2;
    uint32_t completed = 0;
    uint64_t callback = 0;
    uint64_t context = 0;
    uint64_t threadPointer = 0;
    std::atomic<uint64_t> frames{0};
    std::atomic<uint32_t> state{SL_PLAYSTATE_STOPPED};
    std::atomic<int32_t> volume{0};
    std::atomic<bool> mute{false};
    GuestRuntime::Instance* runtime = nullptr;
};

struct OpenSlDataSource
{
    uint64_t locator;
    uint64_t format;
};

struct OpenSlOutputMixLocator
{
    uint32_t type;
    uint32_t padding;
    uint64_t mix;
};

struct OpenSlPcmFormat
{
    uint32_t type;
    uint32_t channels;
    uint32_t rate;
    uint32_t bits;
    uint32_t container;
    uint32_t mask;
    uint32_t endian;
};

struct OpenSlBufferQueueLocator
{
    uint32_t type;
    uint32_t count;
};

static std::mutex objectsMutex;
static std::unordered_map<uint64_t, std::shared_ptr<OpenSlObject>> objects;
static GuestRuntime::Instance* openSlRuntime = nullptr;

template <class T> static bool ReadGuest(const GuestState::MemoryAccessor& memory, uint64_t address, T& value)
{
    return address && memory.Read(memory.context, (GuestState::GuestAddress)address, &value, sizeof(value));
}

template <class T> static bool WriteGuest(const GuestState::MemoryAccessor& memory, uint64_t address, const T& value)
{
    return address && memory.Write(memory.context, (GuestState::GuestAddress)address, &value, sizeof(value));
}

template <class T> static uint32_t Store(const GuestState::MemoryAccessor& memory, uint64_t address, const T& value)
{
    if (WriteGuest(memory, address, value))
    {
        return SL_RESULT_SUCCESS;
    }
    return SL_RESULT_PARAMETER_INVALID;
}

static int InterfaceFor(const GuestState::MemoryAccessor& memory, uint64_t address)
{
    OpenSlId id{};
    if (!ReadGuest(memory, address, id))
    {
        return -1;
    }

    for (size_t index = 0; index < std::size(INTERFACE_FOR_ID); ++index)
    {
        if (memcmp(&id, &INTERFACE_IDS[index], sizeof(id)) == 0)
        {
            return INTERFACE_FOR_ID[index];
        }
    }
    return -1;
}

static bool Offers(bool engine, bool player, int interface)
{
    if (interface == Engine)
    {
        return engine;
    }
    return player && interface >= Play;
}

static uint32_t CheckInterfaces(const GuestState::MemoryAccessor& memory, uint64_t count, uint64_t requested, uint64_t required,
                                bool engine, bool player)
{
    if (count > MAX_REQUESTED_INTERFACES)
    {
        return SL_RESULT_PARAMETER_INVALID;
    }

    for (uint64_t index = 0; index < count; ++index)
    {
        uint64_t id = 0;
        uint32_t mandatory = 0;
        if (!ReadGuest(memory, requested + index * 8, id) || !ReadGuest(memory, required + index * 4, mandatory))
        {
            return SL_RESULT_PARAMETER_INVALID;
        }
        if (mandatory && !Offers(engine, player, InterfaceFor(memory, id)))
        {
            return SL_RESULT_FEATURE_UNSUPPORTED;
        }
    }
    return SL_RESULT_SUCCESS;
}

static std::shared_ptr<OpenSlObject> Find(uint64_t handle)
{
    std::lock_guard<std::mutex> held(objectsMutex);
    auto found = objects.find(handle);
    if (found == objects.end())
    {
        return nullptr;
    }
    return found->second;
}

static uint64_t Publish(const std::shared_ptr<OpenSlObject>& object)
{
    std::lock_guard<std::mutex> held(objectsMutex);
    for (int index = 0; index < InterfaceCount; ++index)
    {
        object->interfaces[index] = (uint64_t)interfaceTables[index].data();
        objects[(uint64_t)&object->interfaces[index]] = object;
    }
    return (uint64_t)&object->interfaces[Object];
}

static bool CallQueueCallback(OpenSlObject& object, uint64_t callback, uint64_t user)
{
    GuestState::Registers registers;
    GuestState::Reset(registers);
    registers.general[0] = (uint64_t)&object.interfaces[Queue];
    registers.general[1] = user;
    registers.threadPointer = object.threadPointer;
    return GuestRuntime::CallGuest(*object.runtime, (GuestState::GuestAddress)callback, registers) == GuestRuntime::Result::Ok;
}

static uint32_t Fill(void* context, void* output, uint32_t frameCount)
{
    OpenSlObject& object = *(OpenSlObject*)context;
    size_t wanted = (size_t)frameCount * object.format.channels * 2;
    size_t filled = 0;
    memset(output, 0, wanted);

    if (object.state != SL_PLAYSTATE_PLAYING)
    {
        return frameCount;
    }

    while (filled < wanted)
    {
        uint64_t callback = 0;
        uint64_t user = 0;
        {
            std::lock_guard<std::mutex> held(object.mutex);
            if (object.buffers.empty())
            {
                break;
            }

            std::vector<uint8_t>& buffer = object.buffers.front();
            size_t bytes = std::min(wanted - filled, buffer.size() - object.offset);
            memcpy((uint8_t*)output + filled, buffer.data() + object.offset, bytes);
            filled += bytes;
            object.offset += bytes;

            if (object.offset == buffer.size())
            {
                object.buffers.pop_front();
                object.offset = 0;
                ++object.completed;
                callback = object.callback;
                user = object.context;
            }
        }

        if (callback && !CallQueueCallback(object, callback, user))
        {
            break;
        }
    }

    float gain = 0.0f;
    if (!object.mute)
    {
        gain = std::pow(10.0f, object.volume.load() / 2000.0f);
    }

    int16_t* samples = (int16_t*)output;
    uint64_t sounding = 0;
    for (size_t index = 0; index < wanted / 2; ++index)
    {
        samples[index] = (int16_t)(samples[index] * gain);
        if (samples[index])
        {
            ++sounding;
        }
    }

    object.frames += frameCount;
    if (Settings::Tracing("audio") && sounding && object.frames % (frameCount * 256ull) == 0)
    {
        fprintf(stderr, "[opensl] played %u frames with %llu nonzero samples\n", frameCount, (unsigned long long)sounding);
    }
    return frameCount;
}

static uint32_t ObjectCall(OpenSlObject& object, unsigned slot, uint64_t first, uint64_t second, const GuestState::MemoryAccessor& memory)
{
    switch (slot)
    {
        case 0:
        case 1:
        {
            uint32_t result = SL_RESULT_SUCCESS;
            if (object.player && !object.device &&
                AudioDevice::Open(object.format, Fill, &object, object.device) != AudioDevice::Result::Ok)
            {
                result = SL_RESULT_RESOURCE_ERROR;
            }
            object.realized = result == SL_RESULT_SUCCESS;
            return result;
        }

        case 2:
        {
            uint32_t state = SL_OBJECT_STATE_UNREALIZED;
            if (object.realized)
            {
                state = SL_OBJECT_STATE_REALIZED;
            }
            return Store(memory, first, state);
        }

        case 3:
        {
            int interface = InterfaceFor(memory, first);
            bool supported = Offers(object.engine, object.player, interface);
            uint64_t handle = 0;
            if (supported)
            {
                handle = (uint64_t)&object.interfaces[interface];
            }

            if (!WriteGuest(memory, second, handle))
            {
                return SL_RESULT_PARAMETER_INVALID;
            }
            if (!supported)
            {
                return SL_RESULT_FEATURE_UNSUPPORTED;
            }
            return SL_RESULT_SUCCESS;
        }

        case 6:
        {
            AudioDevice::Close(object.device);
            std::lock_guard<std::mutex> held(objectsMutex);
            for (uint64_t& interface : object.interfaces)
            {
                objects.erase((uint64_t)&interface);
            }
            return SL_RESULT_SUCCESS;
        }

        case 4:
        case 5:
        case 7:
        case 9:
            return SL_RESULT_SUCCESS;

        default:
            return SL_RESULT_FEATURE_UNSUPPORTED;
    }
}

static bool ConfigurePlayer(OpenSlObject& player, uint64_t sourceAddress, uint64_t sinkAddress, const GuestState::MemoryAccessor& memory)
{
    OpenSlDataSource source{};
    OpenSlDataSource sink{};
    OpenSlOutputMixLocator mix{};
    OpenSlPcmFormat pcm{};
    OpenSlBufferQueueLocator locator{};

    if (!ReadGuest(memory, sinkAddress, sink) || !ReadGuest(memory, sink.locator, mix) || !ReadGuest(memory, sourceAddress, source) ||
        !ReadGuest(memory, source.format, pcm) || !ReadGuest(memory, source.locator, locator))
    {
        return false;
    }

    bool supportedPcm = pcm.type == SL_DATAFORMAT_PCM && pcm.bits == SL_PCMSAMPLEFORMAT_FIXED_16 &&
                        pcm.container == SL_PCMSAMPLEFORMAT_FIXED_16 && pcm.endian == SL_BYTEORDER_LITTLEENDIAN && pcm.channels >= 1 &&
                        pcm.channels <= AudioDevice::MAXIMUM_CHANNELS && pcm.rate >= MIN_MILLIHERTZ && pcm.rate <= MAX_MILLIHERTZ;
    bool supportedQueue = (locator.type == SL_DATALOCATOR_BUFFERQUEUE || locator.type == SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE) &&
                          locator.count > 0 && locator.count <= MAX_QUEUED_BUFFERS;
    if (mix.type != SL_DATALOCATOR_OUTPUTMIX || !supportedPcm || !supportedQueue)
    {
        return false;
    }

    std::shared_ptr<OpenSlObject> outputMix = Find(mix.mix);
    if (!outputMix || !outputMix->realized || outputMix->engine || outputMix->player)
    {
        return false;
    }

    player.format.sampleRate = pcm.rate / 1000;
    player.format.channels = pcm.channels;
    player.format.sampleFormat = AudioDevice::SampleFormat::Signed16;
    player.capacity = locator.count;

    GuestState::GuestAddress pointer{};
    bool allocated = GuestRuntime::AllocateThreadPointer(*player.runtime, pointer) == GuestRuntime::Result::Ok;
    player.threadPointer = (uint64_t)pointer;
    return allocated;
}

static uint32_t CreateObject(OpenSlObject& owner, bool player, const GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t objectOut = registers.general[1];
    int interfaceArguments = 2;
    if (player)
    {
        interfaceArguments = 4;
    }

    uint32_t interfaces = CheckInterfaces(memory, registers.general[interfaceArguments], registers.general[interfaceArguments + 1],
                                          registers.general[interfaceArguments + 2], false, player);
    bool cleared = WriteGuest(memory, objectOut, uint64_t(0));
    if (interfaces != SL_RESULT_SUCCESS)
    {
        return interfaces;
    }
    if (!cleared)
    {
        return SL_RESULT_PARAMETER_INVALID;
    }

    std::shared_ptr<OpenSlObject> created = std::make_shared<OpenSlObject>();
    created->runtime = owner.runtime;
    created->player = player;

    bool valid = owner.engine && owner.realized;
    if (valid && player)
    {
        valid = ConfigurePlayer(*created, registers.general[2], registers.general[3], memory);
    }

    uint64_t handle = 0;
    if (valid)
    {
        handle = Publish(created);
    }
    if (!WriteGuest(memory, objectOut, handle) || !valid)
    {
        return SL_RESULT_PARAMETER_INVALID;
    }
    return SL_RESULT_SUCCESS;
}

static uint32_t EngineCall(OpenSlObject& object, unsigned slot, const GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    switch (slot)
    {
        case 2:
            return CreateObject(object, true, registers, memory);

        case 7:
            return CreateObject(object, false, registers, memory);

        default:
            return SL_RESULT_FEATURE_UNSUPPORTED;
    }
}

static uint32_t PlayCall(OpenSlObject& object, unsigned slot, uint64_t first, const GuestState::MemoryAccessor& memory)
{
    switch (slot)
    {
        case 0:
        {
            if (first < SL_PLAYSTATE_STOPPED || first > SL_PLAYSTATE_PLAYING || !object.realized)
            {
                return SL_RESULT_PARAMETER_INVALID;
            }

            object.state = (uint32_t)first;
            AudioDevice::Result changed;
            if (first == SL_PLAYSTATE_PLAYING)
            {
                changed = AudioDevice::Start(*object.device);
            }
            else
            {
                changed = AudioDevice::Stop(*object.device);
            }

            if (changed != AudioDevice::Result::Ok)
            {
                return SL_RESULT_RESOURCE_ERROR;
            }
            return SL_RESULT_SUCCESS;
        }

        case 1:
            return Store(memory, first, object.state.load());

        case 2:
            return Store(memory, first, SL_TIME_UNKNOWN);

        case 3:
            return Store(memory, first, uint32_t(object.frames.load() * 1000 / object.format.sampleRate));

        case 4:
        case 5:
        case 8:
        case 10:
            return SL_RESULT_SUCCESS;

        default:
            return SL_RESULT_FEATURE_UNSUPPORTED;
    }
}

static uint32_t QueueCall(OpenSlObject& object, unsigned slot, uint64_t first, uint64_t second, const GuestState::MemoryAccessor& memory)
{
    std::lock_guard<std::mutex> held(object.mutex);

    switch (slot)
    {
        case 0:
        {
            if (!first || !second || second > MAX_ENQUEUED_BYTES || second % (object.format.channels * 2))
            {
                return SL_RESULT_PARAMETER_INVALID;
            }
            if (object.buffers.size() >= object.capacity)
            {
                return SL_RESULT_BUFFER_INSUFFICIENT;
            }

            std::vector<uint8_t> data((size_t)second);
            if (!memory.Read(memory.context, (GuestState::GuestAddress)first, data.data(), second))
            {
                return SL_RESULT_PARAMETER_INVALID;
            }
            object.buffers.push_back(std::move(data));
            return SL_RESULT_SUCCESS;
        }

        case 1:
            object.buffers.clear();
            object.offset = 0;
            object.completed = 0;
            return SL_RESULT_SUCCESS;

        case 2:
        {
            uint32_t state[2] = {(uint32_t)object.buffers.size(), object.completed};
            return Store(memory, first, state);
        }

        case 3:
            object.callback = first;
            object.context = second;
            return SL_RESULT_SUCCESS;

        default:
            return SL_RESULT_FEATURE_UNSUPPORTED;
    }
}

static uint32_t VolumeCall(OpenSlObject& object, unsigned slot, uint64_t first, const GuestState::MemoryAccessor& memory)
{
    switch (slot)
    {
        case 0:
        {
            int32_t level = (int16_t)first;
            if (level < SL_MILLIBEL_MIN || level > 0)
            {
                return SL_RESULT_PARAMETER_INVALID;
            }
            object.volume = level;
            return SL_RESULT_SUCCESS;
        }

        case 1:
            return Store(memory, first, (int16_t)object.volume.load());

        case 2:
            return Store(memory, first, int16_t(0));

        case 3:
            object.mute = first != 0;
            return SL_RESULT_SUCCESS;

        case 4:
            return Store(memory, first, (uint32_t)object.mute.load());

        default:
            return SL_RESULT_FEATURE_UNSUPPORTED;
    }
}

static uint32_t ConfigurationCall(unsigned slot, const GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    if (slot != 0)
    {
        return SL_RESULT_FEATURE_UNSUPPORTED;
    }

    char key[64]{};
    bool terminated = false;
    for (size_t index = 0; index < sizeof(key) - 1; ++index)
    {
        if (!ReadGuest(memory, registers.general[1] + index, key[index]))
        {
            break;
        }
        if (key[index] == '\0')
        {
            terminated = true;
            break;
        }
    }

    uint32_t value = 0;
    bool known = strcmp(key, "androidPlaybackStreamType") == 0 || strcmp(key, "androidPerformanceMode") == 0;
    if (terminated && known && registers.general[3] == sizeof(value) && ReadGuest(memory, registers.general[2], value))
    {
        return SL_RESULT_SUCCESS;
    }
    return SL_RESULT_FEATURE_UNSUPPORTED;
}

static uint32_t Call(OpenSlObject& object, unsigned kind, unsigned slot, const GuestState::Registers& registers,
                     const GuestState::MemoryAccessor& memory)
{
    uint64_t first = registers.general[1];
    uint64_t second = registers.general[2];

    switch (kind)
    {
        case Object:
            return ObjectCall(object, slot, first, second, memory);

        case Engine:
            return EngineCall(object, slot, registers, memory);

        case Play:
            return PlayCall(object, slot, first, memory);

        case Queue:
            return QueueCall(object, slot, first, second, memory);

        case Volume:
            return VolumeCall(object, slot, first, memory);

        default:
            return ConfigurationCall(slot, registers, memory);
    }
}

static AbiBridge::Result Dispatch(void* context, GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    unsigned operation = (unsigned)(uintptr_t)context;
    unsigned kind = operation / SLOTS_PER_INTERFACE;
    unsigned slot = operation % SLOTS_PER_INTERFACE;

    uint32_t result = SL_RESULT_PARAMETER_INVALID;
    std::shared_ptr<OpenSlObject> object = Find(registers.general[0]);
    if (object && (uint64_t)&object->interfaces[kind] == registers.general[0])
    {
        result = Call(*object, kind, slot, registers, memory);
    }

    if (result != SL_RESULT_SUCCESS && Settings::Tracing("audio"))
    {
        fprintf(stderr, "[opensl] interface %u slot %u -> %u\n", kind, slot, result);
    }

    registers.general[0] = result;
    return AbiBridge::Result::Ok;
}

static AbiBridge::Result CreateEngine(void*, GuestState::Registers& registers, const GuestState::MemoryAccessor& memory)
{
    uint64_t engineOut = registers.general[0];
    uint32_t interfaces = CheckInterfaces(memory, registers.general[3], registers.general[4], registers.general[5], true, false);
    bool cleared = WriteGuest(memory, engineOut, uint64_t(0));
    if (interfaces != SL_RESULT_SUCCESS)
    {
        registers.general[0] = interfaces;
        return AbiBridge::Result::Ok;
    }
    if (!cleared)
    {
        registers.general[0] = SL_RESULT_PARAMETER_INVALID;
        return AbiBridge::Result::Ok;
    }

    std::shared_ptr<OpenSlObject> object = std::make_shared<OpenSlObject>();
    object->engine = true;
    object->runtime = openSlRuntime;
    registers.general[0] = Store(memory, engineOut, Publish(object));
    return AbiBridge::Result::Ok;
}

static bool Registered(AbiBridge::Result result)
{
    return result == AbiBridge::Result::Ok || result == AbiBridge::Result::AlreadyRegistered;
}

NativeActivity::Result NativeActivity::RegisterOpenSlFunctions(GuestRuntime::Instance& instance)
{
    openSlRuntime = &instance;
    AbiBridge::Registry& registry = GuestRuntime::BridgeRegistry(instance);

    for (size_t index = 0; index < std::size(INTERFACE_IDS); ++index)
    {
        interfaceIdPointers[index] = &INTERFACE_IDS[index];
        GuestState::GuestAddress address = (GuestState::GuestAddress)(uint64_t)&interfaceIdPointers[index];
        if (!Registered(AbiBridge::RegisterHostData(registry, INTERFACE_ID_NAMES[index], address, sizeof(uint64_t))))
        {
            return Result::JniRegistrationFailed;
        }
    }

    for (unsigned kind = 0; kind < InterfaceCount; ++kind)
    {
        for (unsigned slot = 0; slot < SLOTS_PER_INTERFACE; ++slot)
        {
            std::string name = "acl_opensl_" + std::to_string(kind) + "_" + std::to_string(slot);
            void* operation = (void*)(uintptr_t)(kind * SLOTS_PER_INTERFACE + slot);
            GuestState::GuestAddress stub{};
            if (!Registered(AbiBridge::RegisterHostHandler(registry, name, Dispatch, operation)) ||
                AbiBridge::LookupGuestStub(registry, name, stub) != AbiBridge::Result::Ok)
            {
                return Result::JniRegistrationFailed;
            }
            interfaceTables[kind][slot] = (uint64_t)stub;
        }
    }

    if (!Registered(AbiBridge::RegisterHostHandler(registry, "slCreateEngine", CreateEngine, nullptr)))
    {
        return Result::JniRegistrationFailed;
    }
    return Result::Ok;
}
