#include "waylandsplash.h"

#include <QByteArray>
#include <QImage>
#include <QPainter>
#include <QSocketNotifier>
#include <QtGlobal>

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_WAYLAND_CLIENT)

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace {

const wl_interface *kNullTypes[] = {
    nullptr,
    nullptr,
    nullptr,
    nullptr,
};

const wl_message kLayerSurfaceRequests[8] = {
    {"set_size", "uu", kNullTypes},
    {"set_anchor", "u", kNullTypes},
    {"set_exclusive_zone", "i", kNullTypes},
    {"set_margin", "iiii", kNullTypes},
    {"set_keyboard_interactivity", "u", kNullTypes},
    {"get_popup", "o", kNullTypes},
    {"ack_configure", "u", kNullTypes},
    {"destroy", "", kNullTypes},
};

const wl_message kLayerSurfaceEvents[2] = {
    {"configure", "uuu", kNullTypes},
    {"closed", "", kNullTypes},
};

const wl_interface kLayerSurfaceInterface = {
    "zwlr_layer_surface_v1",
    1,
    8,
    kLayerSurfaceRequests,
    2,
    kLayerSurfaceEvents,
};

const wl_interface *kLayerShellTypes[] = {
    &kLayerSurfaceInterface,
    &wl_surface_interface,
    &wl_output_interface,
    nullptr,
    nullptr,
};

const wl_message kLayerShellRequests[1] = {
    {"get_layer_surface", "no?ous", kLayerShellTypes},
};

const wl_interface kLayerShellInterface = {
    "zwlr_layer_shell_v1",
    1,
    1,
    kLayerShellRequests,
    0,
    nullptr,
};

int createAnonymousShmFile(int size)
{
    int fd = -1;
#if defined(MFD_CLOEXEC)
    fd = ::memfd_create("netzac-splash", MFD_CLOEXEC);
#endif
    if (fd < 0) {
        const char *runtimeDir = std::getenv("XDG_RUNTIME_DIR");
        const char *baseDir = (runtimeDir && *runtimeDir) ? runtimeDir : "/tmp";
        QByteArray tmpl = QByteArray(baseDir) + "/netzac-splash-XXXXXX";
        fd = ::mkstemp(tmpl.data());
        if (fd >= 0) {
            ::unlink(tmpl.constData());
            ::fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
    }
    if (fd < 0)
        return -1;

    int rc = -1;
    do {
        rc = ::ftruncate(fd, size);
    } while (rc < 0 && errno == EINTR);
    if (rc < 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

}  // namespace

WaylandLayerSplash::~WaylandLayerSplash()
{
    close();
}

void WaylandLayerSplash::onRegistryGlobal(
    void *data,
    wl_registry *registry,
    uint32_t name,
    const char *interface,
    uint32_t version)
{
    auto *self = static_cast<WaylandLayerSplash *>(data);
    if (!self || !interface)
        return;

    if (std::strcmp(interface, wl_compositor_interface.name) == 0 && !self->m_compositor) {
        const uint32_t bindVer = std::min<uint32_t>(version, 4u);
        self->m_compositorVersion = bindVer;
        self->m_compositor = static_cast<wl_compositor *>(
            wl_registry_bind(registry, name, &wl_compositor_interface, bindVer));
    } else if (std::strcmp(interface, wl_shm_interface.name) == 0 && !self->m_shm) {
        self->m_shm = static_cast<wl_shm *>(
            wl_registry_bind(registry, name, &wl_shm_interface, 1u));
    } else if (std::strcmp(interface, kLayerShellInterface.name) == 0 && !self->m_layerShell) {
        self->m_layerShell = static_cast<wl_proxy *>(
            wl_registry_bind(registry, name, &kLayerShellInterface, 1u));
    }
}

void WaylandLayerSplash::onRegistryGlobalRemove(void *, wl_registry *, uint32_t) {}

void WaylandLayerSplash::onLayerConfigure(
    void *data,
    wl_proxy *proxy,
    uint32_t serial,
    uint32_t,
    uint32_t)
{
    auto *self = static_cast<WaylandLayerSplash *>(data);
    wl_proxy_marshal_flags(
        proxy,
        6,
        nullptr,
        wl_proxy_get_version(proxy),
        0,
        serial);
    if (self)
        self->m_configured = true;
}

void WaylandLayerSplash::onLayerClosed(void *data, wl_proxy *)
{
    if (auto *self = static_cast<WaylandLayerSplash *>(data))
        self->m_closed = true;
}

void WaylandLayerSplash::onBufferRelease(void *data, wl_buffer *)
{
    if (auto *slot = static_cast<BufferSlot *>(data))
        slot->busy = false;
}

bool WaylandLayerSplash::allocateShmBuffers()
{
    const int slotBytes = m_stride * m_pixelH;
    m_shmSize = slotBytes * 2;
    const int fd = createAnonymousShmFile(m_shmSize);
    if (fd < 0)
        return false;

    void *mapped = ::mmap(nullptr, static_cast<size_t>(m_shmSize), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
        ::close(fd);
        return false;
    }

    m_shmData = static_cast<unsigned char *>(mapped);
    m_shmPool = wl_shm_create_pool(m_shm, fd, m_shmSize);
    ::close(fd);
    if (!m_shmPool)
        return false;

    static const wl_buffer_listener kBufferListener = {
        &WaylandLayerSplash::onBufferRelease,
    };

    for (int i = 0; i < 2; ++i) {
        m_slots[i].offset = i * slotBytes;
        m_slots[i].data = m_shmData + m_slots[i].offset;
        m_slots[i].busy = false;
        m_slots[i].buffer = wl_shm_pool_create_buffer(
            m_shmPool,
            m_slots[i].offset,
            m_pixelW,
            m_pixelH,
            m_stride,
            WL_SHM_FORMAT_ARGB8888);
        if (!m_slots[i].buffer)
            return false;
        wl_buffer_add_listener(m_slots[i].buffer, &kBufferListener, &m_slots[i]);
    }
    return true;
}

void WaylandLayerSplash::handleSocketReadable()
{
    if (!m_display)
        return;
    if (wl_display_dispatch(m_display) < 0 || m_closed)
        close();
}

bool WaylandLayerSplash::show(
    int logicalWidth,
    int logicalHeight,
    int scale,
    const std::function<void(QPainter &, int, int)> &paintFn)
{
    close();

    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        return false;
    if (logicalWidth <= 0 || logicalHeight <= 0)
        return false;

    m_display = wl_display_connect(nullptr);
    if (!m_display)
        return false;

    static const wl_registry_listener kRegListener = {
        &WaylandLayerSplash::onRegistryGlobal,
        &WaylandLayerSplash::onRegistryGlobalRemove,
    };

    m_registry = wl_display_get_registry(m_display);
    if (!m_registry) {
        close();
        return false;
    }
    wl_registry_add_listener(m_registry, &kRegListener, this);
    if (wl_display_roundtrip(m_display) < 0) {
        close();
        return false;
    }

    if (!m_compositor || !m_shm || !m_layerShell) {
        close();
        return false;
    }

    m_logicalW = logicalWidth;
    m_logicalH = logicalHeight;
    m_scale = std::max(1, scale);
    m_pixelW = m_logicalW * m_scale;
    m_pixelH = m_logicalH * m_scale;
    m_stride = m_pixelW * 4;

    m_surface = wl_compositor_create_surface(m_compositor);
    if (!m_surface) {
        close();
        return false;
    }

    if (wl_region *inputRegion = wl_compositor_create_region(m_compositor)) {
        wl_surface_set_input_region(m_surface, inputRegion);
        wl_region_destroy(inputRegion);
    }
    if (wl_region *opaqueRegion = wl_compositor_create_region(m_compositor)) {
        wl_region_add(opaqueRegion, 0, 0, m_logicalW, m_logicalH);
        wl_surface_set_opaque_region(m_surface, opaqueRegion);
        wl_region_destroy(opaqueRegion);
    }

    m_layerSurface = wl_proxy_marshal_flags(
        m_layerShell,
        0,
        &kLayerSurfaceInterface,
        wl_proxy_get_version(m_layerShell),
        0,
        nullptr,
        m_surface,
        nullptr,
        static_cast<uint32_t>(2), // ZWLR_LAYER_SHELL_V1_LAYER_TOP
        "netzac-splash");
    if (!m_layerSurface) {
        close();
        return false;
    }

    using WaylandListenerFn = void (*)(void);
    static WaylandListenerFn kLayerSurfaceListeners[] = {
        reinterpret_cast<WaylandListenerFn>(&WaylandLayerSplash::onLayerConfigure),
        reinterpret_cast<WaylandListenerFn>(&WaylandLayerSplash::onLayerClosed),
    };
    wl_proxy_add_listener(m_layerSurface, kLayerSurfaceListeners, this);

    // Set size, anchor=0 (centered), exclusive_zone=0, keyboard_interactivity=0 (none).
    wl_proxy_marshal_flags(
        m_layerSurface, 0, nullptr, wl_proxy_get_version(m_layerSurface), 0,
        static_cast<uint32_t>(m_logicalW), static_cast<uint32_t>(m_logicalH));
    wl_proxy_marshal_flags(
        m_layerSurface, 1, nullptr, wl_proxy_get_version(m_layerSurface), 0,
        static_cast<uint32_t>(0));
    wl_proxy_marshal_flags(
        m_layerSurface, 2, nullptr, wl_proxy_get_version(m_layerSurface), 0,
        static_cast<int32_t>(0));
    wl_proxy_marshal_flags(
        m_layerSurface, 4, nullptr, wl_proxy_get_version(m_layerSurface), 0,
        static_cast<uint32_t>(0));

    wl_surface_commit(m_surface);
    if (wl_display_roundtrip(m_display) < 0) {
        close();
        return false;
    }
    if (!m_configured && wl_display_roundtrip(m_display) < 0) {
        close();
        return false;
    }
    if (!m_configured || m_closed) {
        close();
        return false;
    }

    if (!allocateShmBuffers()) {
        close();
        return false;
    }

    m_notifier = new QSocketNotifier(wl_display_get_fd(m_display), QSocketNotifier::Read);
    QObject::connect(m_notifier, &QSocketNotifier::activated, m_notifier, [this]() {
        handleSocketReadable();
    });

    m_active = true;
    present(paintFn);
    return m_active;
}

void WaylandLayerSplash::present(const std::function<void(QPainter &, int, int)> &paintFn)
{
    if (!m_active || !m_display || !m_surface || !m_layerSurface || m_closed)
        return;

    while (wl_display_prepare_read(m_display) != 0)
        wl_display_dispatch_pending(m_display);
    pollfd pfd{};
    pfd.fd = wl_display_get_fd(m_display);
    pfd.events = POLLIN;
    if (::poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN))
        wl_display_read_events(m_display);
    else
        wl_display_cancel_read(m_display);
    wl_display_dispatch_pending(m_display);

    if (m_closed) {
        close();
        return;
    }

    BufferSlot *slot = !m_slots[0].busy ? &m_slots[0] : (!m_slots[1].busy ? &m_slots[1] : nullptr);
    if (!slot || !slot->buffer || !slot->data)
        return;

    QImage image(slot->data, m_pixelW, m_pixelH, m_stride, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(m_scale);
    image.fill(0xff000000);
    {
        QPainter p(&image);
        if (paintFn)
            paintFn(p, m_logicalW, m_logicalH);
    }

    slot->busy = true;
    if (m_compositorVersion >= 3)
        wl_surface_set_buffer_scale(m_surface, m_scale);
    wl_surface_attach(m_surface, slot->buffer, 0, 0);
    if (m_compositorVersion >= 4)
        wl_surface_damage_buffer(m_surface, 0, 0, m_pixelW, m_pixelH);
    else
        wl_surface_damage(m_surface, 0, 0, m_logicalW, m_logicalH);
    wl_surface_commit(m_surface);
    wl_display_flush(m_display);
}

void WaylandLayerSplash::close()
{
    m_active = false;
    m_configured = false;
    m_closed = false;

    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
        m_notifier = nullptr;
    }

    if (m_layerSurface) {
        wl_proxy_marshal_flags(
            m_layerSurface,
            7,
            nullptr,
            wl_proxy_get_version(m_layerSurface),
            WL_MARSHAL_FLAG_DESTROY);
        m_layerSurface = nullptr;
    }

    if (m_surface) {
        wl_surface_destroy(m_surface);
        m_surface = nullptr;
    }

    for (BufferSlot &slot : m_slots) {
        if (slot.buffer) {
            wl_buffer_destroy(slot.buffer);
            slot.buffer = nullptr;
        }
        slot.data = nullptr;
        slot.offset = 0;
        slot.busy = false;
    }

    if (m_shmPool) {
        wl_shm_pool_destroy(m_shmPool);
        m_shmPool = nullptr;
    }

    if (m_shmData && m_shmData != MAP_FAILED && m_shmSize > 0) {
        ::munmap(m_shmData, static_cast<size_t>(m_shmSize));
    }
    m_shmData = nullptr;
    m_shmSize = 0;

    if (m_layerShell) {
        wl_proxy_destroy(m_layerShell);
        m_layerShell = nullptr;
    }
    if (m_shm) {
        wl_shm_destroy(m_shm);
        m_shm = nullptr;
    }
    if (m_compositor) {
        wl_compositor_destroy(m_compositor);
        m_compositor = nullptr;
    }
    if (m_registry) {
        wl_registry_destroy(m_registry);
        m_registry = nullptr;
    }
    if (m_display) {
        wl_display_flush(m_display);
        wl_display_disconnect(m_display);
        m_display = nullptr;
    }
}

bool WaylandLayerSplash::isActive() const
{
    return m_active;
}

#else

WaylandLayerSplash::~WaylandLayerSplash() = default;

bool WaylandLayerSplash::show(
    int,
    int,
    int,
    const std::function<void(QPainter &, int, int)> &)
{
    return false;
}

void WaylandLayerSplash::present(const std::function<void(QPainter &, int, int)> &) {}

void WaylandLayerSplash::close() {}

bool WaylandLayerSplash::isActive() const
{
    return false;
}

#endif
