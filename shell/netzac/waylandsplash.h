#pragma once

#include <QtGlobal>

#include <cstdint>
#include <functional>

class QPainter;
class QSocketNotifier;

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_WAYLAND_CLIENT)
struct wl_buffer;
struct wl_compositor;
struct wl_display;
struct wl_proxy;
struct wl_registry;
struct wl_shm;
struct wl_shm_pool;
struct wl_surface;
#endif

class WaylandLayerSplash {
public:
    WaylandLayerSplash() = default;
    ~WaylandLayerSplash();

    WaylandLayerSplash(const WaylandLayerSplash &) = delete;
    WaylandLayerSplash &operator=(const WaylandLayerSplash &) = delete;

    bool show(
        int logicalWidth,
        int logicalHeight,
        int scale,
        const std::function<void(QPainter &, int, int)> &paintFn);
    void present(const std::function<void(QPainter &, int, int)> &paintFn);
    void close();
    bool isActive() const;

private:
#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_WAYLAND_CLIENT)
    struct BufferSlot {
        wl_buffer *buffer = nullptr;
        unsigned char *data = nullptr;
        int offset = 0;
        bool busy = false;
    };

    static void onRegistryGlobal(
        void *data,
        wl_registry *registry,
        uint32_t name,
        const char *interface,
        uint32_t version);
    static void onRegistryGlobalRemove(void *data, wl_registry *registry, uint32_t name);
    static void onLayerConfigure(
        void *data,
        wl_proxy *proxy,
        uint32_t serial,
        uint32_t width,
        uint32_t height);
    static void onLayerClosed(void *data, wl_proxy *proxy);
    static void onBufferRelease(void *data, wl_buffer *buffer);

    bool allocateShmBuffers();
    void handleSocketReadable();

    wl_display *m_display = nullptr;
    wl_registry *m_registry = nullptr;
    wl_compositor *m_compositor = nullptr;
    wl_shm *m_shm = nullptr;
    wl_proxy *m_layerShell = nullptr;
    wl_surface *m_surface = nullptr;
    wl_proxy *m_layerSurface = nullptr;
    wl_shm_pool *m_shmPool = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    unsigned char *m_shmData = nullptr;
    int m_shmSize = 0;
    BufferSlot m_slots[2];
    int m_logicalW = 0;
    int m_logicalH = 0;
    int m_scale = 1;
    int m_pixelW = 0;
    int m_pixelH = 0;
    int m_stride = 0;
    uint32_t m_compositorVersion = 1;
    bool m_configured = false;
    bool m_closed = false;
    bool m_active = false;
#endif
};
