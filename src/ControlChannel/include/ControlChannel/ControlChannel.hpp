#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ControlChannel
{
    inline constexpr const char* DESCRIPTOR_SETTING = "control-fd";
    inline constexpr uint32_t PROTOCOL_VERSION = 3;
    inline constexpr int INVALID_FILE_DESCRIPTOR = -1;
    inline constexpr uint32_t FRAME_BUFFER_COUNT = 3;
    inline constexpr uint32_t MAX_FRAME_BUFFERS = 8;
    inline constexpr uint32_t MAX_PLANES = 4;
    inline constexpr uint32_t MAX_DESCRIPTORS = MAX_FRAME_BUFFERS;
    inline constexpr uint32_t MAX_FORMAT_ENTRIES = 4096;
    inline constexpr uint32_t FORMAT_ARGB8888 = 0x34325241;
    inline constexpr uint32_t FORMAT_XRGB8888 = 0x34325258;
    inline constexpr uint32_t FORMAT_ABGR8888 = 0x34324241;
    inline constexpr uint32_t FORMAT_XBGR8888 = 0x34324258;
    inline constexpr uint64_t MODIFIER_LINEAR = 0;
    inline constexpr uint64_t MODIFIER_INVALID = 0x00ffffffffffffffull;
    inline constexpr uint32_t MAX_NAME_BYTES = 256;
    inline constexpr uint32_t MAX_TEXT_BYTES = 512;
    inline constexpr uint32_t MAX_TAG_BYTES = 64;
    inline constexpr uint32_t PHASE_COUNT = 4;
    inline constexpr size_t MAX_CLIPBOARD_BYTES = 16u << 20;
    inline constexpr int CLIPBOARD_TIMEOUT_MILLIS = 2000;
    inline constexpr uint32_t ICON_SIZE = 128;
    inline constexpr size_t ICON_BYTES = (size_t)ICON_SIZE * ICON_SIZE * 4;

    enum class Result : uint8_t
    {
        Ok,
        NotOpen,
        AlreadyOpen,
        InvalidArgument,
        NotConfigured,
        PeerClosed,
        WouldBlock,
        SendFailed,
        ReceiveFailed,
        Malformed,
        VersionMismatch
    };

    enum class MessageKind : uint16_t
    {
        Invalid = 0,
        Hello,
        Display,
        Configure,
        RegisterBuffer,
        ForgetBuffers,
        FrameReady,
        BufferReleased,
        RequestFrame,
        PresentDone,
        Input,
        Stop,
        SetTitle,
        SetFullscreen,
        Progress,
        Statistics,
        Log,
        GuestPresents,
        LaunchPackage,
        Exit,
        SetClipboard,
        ReadClipboard,
        SetIcon
    };

    enum class InputKind : uint8_t
    {
        Touch,
        Key
    };

    enum class FrameLayer : uint8_t
    {
        Guest,
        Window,
        Overlay
    };

    enum class BufferKind : uint8_t
    {
        Shared,
        Dmabuf
    };

    struct HelloPayload
    {
        uint32_t version;
        uint32_t width;
        uint32_t height;
        char title[MAX_NAME_BYTES];
        char packageName[MAX_NAME_BYTES];
    };

    struct DisplayPayload
    {
        uint32_t width;
        uint32_t height;
        uint32_t refreshMilliHertz;
        uint32_t scale;
        int32_t physicalWidthMm;
        int32_t physicalHeightMm;
        uint64_t renderDevice;
        uint32_t formatCount;
        bool dmabufAvailable;
    };

    struct FormatEntry
    {
        uint32_t format;
        uint32_t padding;
        uint64_t modifier;
    };

    struct ConfigurePayload
    {
        uint32_t width;
        uint32_t height;
        bool fullscreen;
        bool maximized;
    };

    struct RegisterBufferPayload
    {
        uint32_t generation;
        uint32_t index;
        BufferKind kind;
        uint32_t width;
        uint32_t height;
        uint32_t format;
        uint64_t modifier;
        uint32_t planeCount;
        uint32_t offsets[MAX_PLANES];
        uint32_t strides[MAX_PLANES];
    };

    struct ForgetBuffersPayload
    {
        uint32_t generation;
    };

    struct FrameReadyPayload
    {
        uint32_t generation;
        uint32_t index;
        uint64_t sequence;
        uint64_t frameTimeNanos;
        bool hasFence;
        FrameLayer layer;
    };

    struct BufferReleasedPayload
    {
        uint32_t generation;
        uint32_t index;
    };

    struct TitlePayload
    {
        char title[MAX_NAME_BYTES];
    };

    struct FullscreenPayload
    {
        bool fullscreen;
    };

    struct PresentDonePayload
    {
        uint64_t frameTimeNanos;
    };

    struct InputPayload
    {
        InputKind kind;
        int32_t action;
        int32_t pointerId;
        int32_t keyCode;
        uint32_t unicode;
        int32_t metaState;
        float x;
        float y;
        uint64_t timeNanos;
    };

    struct ProgressPayload
    {
        char libraryName[MAX_NAME_BYTES];
        uint64_t functionsDiscovered;
        uint64_t functionsTranslated;
        uint64_t blocksTranslated;
        uint64_t sizeBytes;
        uint64_t memoryBytes;
        uint64_t memoryBudgetBytes;
        double elapsedSeconds;
        float phases[PHASE_COUNT];
        uint32_t translatorVersion;
        bool cacheHit;
    };

    struct StatisticsPayload
    {
        uint64_t blocksExecuted;
        uint64_t blocksTranslated;
        uint64_t blocksInterpreted;
        uint64_t trapsHit;
        uint64_t framesPresented;
    };

    struct LogPayload
    {
        uint8_t priority;
        char tag[MAX_TAG_BYTES];
        char text[MAX_TEXT_BYTES];
    };

    inline constexpr uint32_t MAX_PACKAGE_BYTES = 256;

    struct LaunchPackagePayload
    {
        char packageName[MAX_PACKAGE_BYTES];
    };

    struct ExitPayload
    {
        int32_t status;
    };

    struct ClipboardPayload
    {
        bool hasText;
    };

    union Payload
    {
        HelloPayload hello;
        DisplayPayload display;
        ConfigurePayload configure;
        RegisterBufferPayload registerBuffer;
        ForgetBuffersPayload forgetBuffers;
        FrameReadyPayload frameReady;
        BufferReleasedPayload bufferReleased;
        TitlePayload title;
        FullscreenPayload fullscreen;
        PresentDonePayload presentDone;
        InputPayload input;
        ProgressPayload progress;
        StatisticsPayload statistics;
        LogPayload log;
        LaunchPackagePayload launchPackage;
        ExitPayload exit;
        ClipboardPayload clipboard;
    };

    struct Message
    {
        MessageKind kind;
        Payload payload;
    };

    struct Endpoint
    {
        int fileDescriptor = INVALID_FILE_DESCRIPTOR;
        bool peerClosed = false;
        uint64_t messagesSent = 0;
        uint64_t messagesReceived = 0;
        uint64_t malformedReceived = 0;
    };

    Result CreatePair(Endpoint& endpoint, int& peerDescriptor);
    Result Adopt(int fileDescriptor, Endpoint& endpoint);
    Result AdoptFromEnvironment(Endpoint& endpoint);
    void Close(Endpoint& endpoint);

    Result Send(Endpoint& endpoint, const Message& message);
    Result SendWithDescriptors(Endpoint& endpoint, const Message& message, const int* descriptors, uint32_t descriptorCount);

    Result Receive(Endpoint& endpoint, Message& message, int timeoutMillis);
    Result ReceiveWithDescriptors(Endpoint& endpoint, Message& message, int* descriptors, uint32_t& descriptorCount, int timeoutMillis);

    void Prepare(Message& message, MessageKind kind);
    bool CopyText(char* destination, uint32_t capacity, const char* source);

    bool WriteAll(int fileDescriptor, const void* data, size_t sizeBytes, int timeoutMillis);
    bool ReadAll(int fileDescriptor, std::string& data, size_t maxBytes, int timeoutMillis);

    bool PeerHasGone(Endpoint& endpoint);

    bool IsConfigured();
    bool PublishDescriptor(int fileDescriptor);

    const char* ResultName(Result result);
    const char* MessageKindName(MessageKind kind);
}
