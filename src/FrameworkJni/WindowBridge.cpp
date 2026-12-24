#include "FrameworkJni/WindowBridge.hpp"

#include <cerrno>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include "Overlay/FrameRate.hpp"
#include "Overlay/Overlay.hpp"

#if defined(RUNTIME_HAVE_VULKAN)
#include "Settings/Settings.hpp"
#include "VulkanWsi/VulkanWsi.hpp"
#endif

#if defined(RUNTIME_HAVE_GLES)
#include "GlesWsi/GlesWsi.hpp"
#endif

static void HandleFrame(void* context, uint64_t frameTimeNanos)
{
    WindowBridge::Session* session = static_cast<WindowBridge::Session*>(context);
    session->frameArrived = true;
    session->framePending = false;
    session->lastFrameTimeNanos = frameTimeNanos;
}

static constexpr uint64_t INTERACTIVE_RESIZE_INTERVAL_NANOS = 33333333;

static WaylandClient::Surface& DrawnSurface(WindowBridge::Session& session)
{
    if (session.guestPresents)
    {
        return session.overlay;
    }
    return session.surface;
}

static int WatchedDescriptor(const WindowBridge::Session& session)
{
    if (session.isHosted) return session.hosted.signalFileDescriptor;

    return session.connection.fileDescriptor;
}

WindowBridge::Result WindowBridge::Open(uint32_t width, uint32_t height, const char* title, const char* packageName, Session& session)
{
    if (session.open) return Result::AlreadyOpen;

    session.isHosted = HostedWindow::IsRequested();

    if (session.isHosted)
    {
        if (HostedWindow::Open(width, height, title, packageName, session.hosted) != HostedWindow::Result::Ok)
        {
            session.isHosted = false;
            return Result::SurfaceFailed;
        }
    }
    else
    {
        if (WaylandClient::Connect(session.connection) != WaylandClient::Result::Ok) return Result::NoCompositor;

        if (WaylandClient::CreateSurface(session.connection, width, height, title, session.surface, packageName) != WaylandClient::Result::Ok)
        {
            WaylandClient::Disconnect(session.connection);
            return Result::SurfaceFailed;
        }
    }

    session.wakeFileDescriptor = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    session.epollFileDescriptor = epoll_create1(EPOLL_CLOEXEC);

    if (session.wakeFileDescriptor < 0 || session.epollFileDescriptor < 0)
    {
        Close(session);
        return Result::PollFailed;
    }

    epoll_event displayEvent{};
    displayEvent.events = EPOLLIN;
    displayEvent.data.fd = WatchedDescriptor(session);
    epoll_ctl(session.epollFileDescriptor, EPOLL_CTL_ADD, displayEvent.data.fd, &displayEvent);

    epoll_event wakeEvent{};
    wakeEvent.events = EPOLLIN;
    wakeEvent.data.fd = session.wakeFileDescriptor;
    epoll_ctl(session.epollFileDescriptor, EPOLL_CTL_ADD, session.wakeFileDescriptor, &wakeEvent);

    session.open = true;

#if defined(RUNTIME_HAVE_VULKAN)
    if (session.isHosted) VulkanWsi::AttachHostedTarget(&session.hosted, width, height);
    else VulkanWsi::AttachSurfaceTarget(session.connection.display, session.surface.surface);
#endif

#if defined(RUNTIME_HAVE_GLES)
    if (session.isHosted) GlesWsi::AttachHostedTarget(&session.hosted, width, height);
    else GlesWsi::AttachSurfaceTarget(session.connection.display, session.surface.surface, width, height);
#endif

    return Result::Ok;
}

void WindowBridge::Close(Session& session)
{
    if (session.epollFileDescriptor >= 0) close(session.epollFileDescriptor);
    if (session.wakeFileDescriptor >= 0) close(session.wakeFileDescriptor);

    session.epollFileDescriptor = INVALID_FILE_DESCRIPTOR;
    session.wakeFileDescriptor = INVALID_FILE_DESCRIPTOR;

    if (session.isHosted)
    {
        HostedWindow::SendExit(session.hosted, 0);
        HostedWindow::Close(session.hosted);
        session.hostedCurrent = nullptr;
        session.open = false;
        return;
    }

    WaylandClient::DestroySurface(session.overlay);
    WaylandClient::DestroySurface(session.surface);
    WaylandClient::Disconnect(session.connection);

    session.current = nullptr;
    session.open = false;
}

static constexpr uint32_t OPAQUE_BLACK_PIXEL = 0xff000000u;

static void ClearForDrawing(WindowBridge::Session& session)
{
    const Rasterizer::Surface& surface = session.target;
    if (!surface.pixels)
    {
        return;
    }

    uint32_t pixel = OPAQUE_BLACK_PIXEL;
    if (session.transparent || session.guestPresents)
    {
        pixel = 0;
    }

    for (uint32_t row = 0; row < surface.height; row++)
    {
        uint32_t* line = reinterpret_cast<uint32_t*>(surface.pixels + static_cast<size_t>(row) * surface.stride);
        std::fill_n(line, surface.width, pixel);
    }
}

void WindowBridge::SetGuestPresents(Session& session, bool guestPresents)
{
    session.guestPresents = guestPresents;
    if (!guestPresents && session.overlay.surface)
    {
        WaylandClient::DestroySurface(session.overlay);
    }
}

WindowBridge::Result WindowBridge::BeginFrame(Session& session)
{
    if (!session.open) return Result::NotOpen;

    if (session.isHosted)
    {
        HostedWindow::Buffer* hostedBuffer = nullptr;
        if (HostedWindow::AcquireBuffer(session.hosted, hostedBuffer, session.hostedIndex) != HostedWindow::Result::Ok)
        {
            return Result::NoFreeBuffer;
        }

        session.hostedCurrent = hostedBuffer;
        Rasterizer::WrapSurface(hostedBuffer->pixels, session.hosted.width, session.hosted.height, session.hosted.stride, session.target);
        Rasterizer::Begin(session.target, session.canvas);

        ClearForDrawing(session);

        return Result::Ok;
    }

    if (session.guestPresents && !session.overlay.surface &&
        WaylandClient::CreateOverlay(session.connection, session.surface, session.overlay) != WaylandClient::Result::Ok)
    {
        return Result::SurfaceFailed;
    }

    WaylandClient::Surface& surface = DrawnSurface(session);
    if ((surface.width != session.surface.width || surface.height != session.surface.height) &&
        WaylandClient::Resize(session.connection, surface, session.surface.width, session.surface.height) != WaylandClient::Result::Ok)
    {
        return Result::NoFreeBuffer;
    }

    WaylandClient::Buffer* buffer = nullptr;
    if (WaylandClient::AcquireBuffer(surface, buffer) != WaylandClient::Result::Ok)
    {
        if (session.guestPresents)
        {
            return Result::NoFreeBuffer;
        }
        WaylandClient::Roundtrip(session.connection);
        if (WaylandClient::AcquireBuffer(surface, buffer) != WaylandClient::Result::Ok) return Result::NoFreeBuffer;
    }

    session.current = buffer;
    Rasterizer::WrapSurface(buffer->pixels, buffer->width, buffer->height, buffer->stride, session.target);
    Rasterizer::Begin(session.target, session.canvas);

    ClearForDrawing(session);

    return Result::Ok;
}

static void DumpFrame(const uint8_t* pixels, size_t sizeBytes)
{
    const char* path = Settings::Lookup(WindowBridge::FRAME_DUMP_SETTING);
    if (!path || !*path) return;

    FILE* out = fopen(path, "wb");
    if (!out) return;

    fwrite(pixels, 1, sizeBytes, out);
    fclose(out);
}

WindowBridge::Result WindowBridge::EndFrame(Session& session)
{
    if (!session.open) return Result::NotOpen;

    FrameRate::Tick();

    if (session.isHosted)
    {
        if (!session.hostedCurrent) return Result::NoFreeBuffer;

        Overlay::DrawInto(session.hostedCurrent->pixels, session.hosted.width, session.hosted.height, session.hosted.stride);
        DumpFrame(session.hostedCurrent->pixels, session.hostedCurrent->sizeBytes);
        ControlChannel::FrameLayer layer = ControlChannel::FrameLayer::Window;
        if (session.guestPresents)
        {
            layer = ControlChannel::FrameLayer::Overlay;
        }
        HostedWindow::Present(session.hosted, session.hostedIndex, session.lastFrameTimeNanos, layer);
        session.hostedCurrent = nullptr;
        session.hostedIndex = HostedWindow::INVALID_BUFFER_INDEX;
        return Result::Ok;
    }

    if (!session.current) return Result::NoFreeBuffer;

    Overlay::DrawInto(session.current->pixels, session.current->width, session.current->height, session.current->stride);
    DumpFrame(session.current->pixels, session.current->sizeBytes);
    WaylandClient::Present(session.connection, DrawnSurface(session), *session.current);
    session.current = nullptr;
    return Result::Ok;
}

WindowBridge::Result WindowBridge::RequestFrame(Session& session)
{
    if (!session.open) return Result::NotOpen;

    if (session.framePending) return Result::Ok;

    if (session.isHosted)
    {
        if (HostedWindow::RequestFrame(session.hosted) != HostedWindow::Result::Ok) return Result::PollFailed;

        session.framePending = true;
        Wake(session);
        return Result::Ok;
    }

    if (WaylandClient::RequestFrame(session.connection, session.surface, &HandleFrame, &session) != WaylandClient::Result::Ok)
    {
        return Result::PollFailed;
    }

    session.framePending = true;
    Wake(session);
    return Result::Ok;
}

static void ApplyPendingHostedResize(WindowBridge::Session& session)
{
    if (session.hostedCurrent != nullptr) return;

    uint32_t width = 0;
    uint32_t height = 0;

    if (!HostedWindow::ConsumeConfigure(session.hosted, width, height)) return;
    if (width == session.hosted.width && height == session.hosted.height) return;

    HostedWindow::Result resized = HostedWindow::Resize(session.hosted, width, height);

    if (resized != HostedWindow::Result::Ok)
    {
        fprintf(stderr, "[windowbridge] the window host asked for %ux%u and the buffers could not follow: %s\n", width, height,
                HostedWindow::ResultName(resized));
        return;
    }

    fprintf(stderr, "[windowbridge] the window is now %ux%u\n", width, height);

    session.resizedWidth = width;
    session.resizedHeight = height;
    session.resizePending = true;

#if defined(RUNTIME_HAVE_GLES)
    GlesWsi::ResizeSurfaceTarget(width, height);
#endif
}

static void ApplyPendingResize(WindowBridge::Session& session)
{
    if (session.isHosted)
    {
        ApplyPendingHostedResize(session);
        return;
    }

    WaylandClient::Surface& surface = session.surface;

    if (surface.pendingWidth == 0 || surface.pendingHeight == 0) return;
    if (surface.pendingWidth == surface.width && surface.pendingHeight == surface.height) return;

    uint32_t width = surface.pendingWidth;
    uint32_t height = surface.pendingHeight;

    if (session.current != nullptr) return;

    uint64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (session.guestPresents && surface.interactiveResize && now - session.lastResizeNanos < INTERACTIVE_RESIZE_INTERVAL_NANOS)
    {
        return;
    }

    WaylandClient::Result resized = WaylandClient::Resize(session.connection, surface, width, height);

    if (resized == WaylandClient::Result::NoFreeBuffer)
    {
        return;
    }

    if (resized != WaylandClient::Result::Ok)
    {
        fprintf(stderr, "[windowbridge] the compositor asked for %ux%u and the buffers could not follow: %s\n", width, height,
                WaylandClient::ResultName(resized));
        surface.pendingWidth = surface.width;
        surface.pendingHeight = surface.height;
        return;
    }

    fprintf(stderr, "[windowbridge] the window is now %ux%u\n", width, height);
    session.lastResizeNanos = now;

    session.resizedWidth = width;
    session.resizedHeight = height;
    session.resizePending = true;

#if defined(RUNTIME_HAVE_GLES)
    GlesWsi::ResizeSurfaceTarget(width, height);
#endif
}

WindowBridge::Result WindowBridge::Poll(Session& session, int timeoutMillis)
{
    if (!session.open) return Result::NotOpen;

    if (!session.isHosted) WaylandClient::Flush(session.connection);

    epoll_event events[POLL_EVENT_CAPACITY];
    int ready = epoll_wait(session.epollFileDescriptor, events, POLL_EVENT_CAPACITY, timeoutMillis);
    if (ready < 0) return errno == EINTR ? Result::Ok : Result::PollFailed;

    for (int index = 0; index < ready; ++index)
    {
        if (events[index].data.fd == session.wakeFileDescriptor)
        {
            uint64_t drained = 0;
            ssize_t got = read(session.wakeFileDescriptor, &drained, sizeof(drained));
            (void)got;
            continue;
        }

        if (events[index].data.fd != WatchedDescriptor(session)) continue;

        if (session.isHosted)
        {
            HostedWindow::DrainSignal(session.hosted);

            if (HostedWindow::ConsumeFrame(session.hosted))
            {
                session.frameArrived = true;
                session.framePending = false;
                session.lastFrameTimeNanos = session.hosted.lastFrameTimeNanos;
            }

            continue;
        }

        if ((events[index].events & (EPOLLHUP | EPOLLERR)) != 0)
        {
            fprintf(stderr, "[windowbridge] the compositor hung up on the connection\n");
            session.surface.closeRequested = true;
            return Result::NoCompositor;
        }

        if (WaylandClient::DispatchPending(session.connection) != WaylandClient::Result::Ok)
        {
            WaylandClient::ReportConnectionError(session.connection);
            session.surface.closeRequested = true;
            return Result::NoCompositor;
        }
    }

    if (!session.isHosted && WaylandClient::DispatchQueued(session.connection) != WaylandClient::Result::Ok)
    {
        WaylandClient::ReportConnectionError(session.connection);
        session.surface.closeRequested = true;
        return Result::NoCompositor;
    }
    ApplyPendingResize(session);

    return Result::Ok;
}

void WindowBridge::Wake(Session& session)
{
    if (session.wakeFileDescriptor < 0) return;

    uint64_t one = 1;
    ssize_t written = write(session.wakeFileDescriptor, &one, sizeof(one));
    (void)written;
}

bool WindowBridge::NextInputEvent(Session& session, WaylandClient::InputEvent& event)
{
    if (session.isHosted) return HostedWindow::NextInputEvent(session.hosted, event);

    return WaylandClient::NextInputEvent(session.connection, event);
}

bool WindowBridge::SetClipboardText(Session& session, const std::string& text)
{
    if (!session.open)
    {
        return false;
    }
    if (session.isHosted)
    {
        return HostedWindow::SetClipboardText(session.hosted, text);
    }
    return WaylandClient::SetClipboardText(session.connection, text);
}

bool WindowBridge::ClearClipboard(Session& session)
{
    if (!session.open)
    {
        return false;
    }
    if (session.isHosted)
    {
        return HostedWindow::ClearClipboard(session.hosted);
    }
    return WaylandClient::ClearClipboard(session.connection);
}

bool WindowBridge::ClipboardText(Session& session, std::string& text)
{
    if (!session.open)
    {
        return false;
    }
    if (session.isHosted)
    {
        return HostedWindow::ClipboardText(session.hosted, text);
    }
    return WaylandClient::ClipboardText(session.connection, text);
}

bool WindowBridge::ConsumeResize(Session& session, uint32_t& width, uint32_t& height)
{
    if (!session.resizePending) return false;

    session.resizePending = false;
    width = session.resizedWidth;
    height = session.resizedHeight;
    return true;
}

WindowBridge::Result WindowBridge::SetFullscreen(Session& session, bool fullscreen)
{
    if (!session.open) return Result::NotOpen;

    if (session.isHosted)
    {
        return HostedWindow::SetFullscreen(session.hosted, fullscreen) == HostedWindow::Result::Ok ? Result::Ok : Result::NoCompositor;
    }

    return WaylandClient::SetFullscreen(session.surface, fullscreen) == WaylandClient::Result::Ok ? Result::Ok : Result::NoCompositor;
}

bool WindowBridge::SetIcon(Session& session, const std::string& pixels)
{
    if (!session.open)
    {
        return false;
    }
    if (session.isHosted)
    {
        return HostedWindow::SetIcon(session.hosted, pixels);
    }
    return WaylandClient::SetIcon(session.connection, session.surface, pixels, ControlChannel::ICON_SIZE) == WaylandClient::Result::Ok;
}

bool WindowBridge::ConsumeFrame(Session& session)
{
    if (!session.frameArrived) return false;

    session.frameArrived = false;
    return true;
}

bool WindowBridge::IsCloseRequested(Session& session)
{
    if (session.isHosted) return HostedWindow::IsStopRequested(session.hosted);

    return session.surface.closeRequested;
}

uint64_t WindowBridge::LastFrameTimeNanos(Session& session)
{
    return session.lastFrameTimeNanos;
}

const char* WindowBridge::ResultName(Result result)
{
    switch (result)
    {
        case Result::Ok: return "Ok";
        case Result::AlreadyOpen: return "AlreadyOpen";
        case Result::NotOpen: return "NotOpen";
        case Result::NoCompositor: return "NoCompositor";
        case Result::SurfaceFailed: return "SurfaceFailed";
        case Result::NoFreeBuffer: return "NoFreeBuffer";
        case Result::PollFailed: return "PollFailed";
    }
    return "Unknown";
}
