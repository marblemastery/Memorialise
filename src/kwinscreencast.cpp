#include "kwinscreencast.h"

#include "zkde-screencast.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

#include <cstring>
#include <poll.h>
#include <wayland-client.h>

struct ScreencastEvents {
    static KWinScreencast *self(void *data) { return static_cast<KWinScreencast *>(data); }

    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
    {
        if (std::strcmp(interface, zkde_screencast_unstable_v1_interface.name) == 0) {
            self(data)->m_screencast = static_cast<zkde_screencast_unstable_v1 *>(
                wl_registry_bind(registry, name, &zkde_screencast_unstable_v1_interface, qMin(version, 3u)));
        }
    }
    static void globalRemove(void *, wl_registry *, uint32_t) { }

    static void closed(void *data, zkde_screencast_stream_unstable_v1 *) { self(data)->m_closed = true; }
    static void created(void *data, zkde_screencast_stream_unstable_v1 *, uint32_t node) { self(data)->m_node = node; }
    static void failed(void *data, zkde_screencast_stream_unstable_v1 *, const char *message)
    {
        self(data)->m_error = QString::fromUtf8(message);
        self(data)->m_closed = true;
    }
};

KWinScreencast::~KWinScreencast()
{
    if (m_stream)
        zkde_screencast_stream_unstable_v1_close(m_stream);
    if (m_screencast)
        zkde_screencast_unstable_v1_destroy(m_screencast);
    if (m_registry)
        wl_registry_destroy(m_registry);
    if (m_display) {
        wl_display_flush(m_display);
        wl_display_disconnect(m_display);
    }
}

std::optional<uint32_t> KWinScreencast::start(const QString &windowUuid, int timeoutMs)
{
    static const wl_registry_listener registryListener = {ScreencastEvents::global, ScreencastEvents::globalRemove};
    // Newer protocol files add events that version 3, the one bound here, never sends.
    static zkde_screencast_stream_unstable_v1_listener streamListener = {};
    streamListener.closed = ScreencastEvents::closed;
    streamListener.created = ScreencastEvents::created;
    streamListener.failed = ScreencastEvents::failed;

    m_display = wl_display_connect(nullptr);
    if (!m_display) {
        m_error = QStringLiteral("no Wayland session");
        return {};
    }
    m_registry = wl_display_get_registry(m_display);
    wl_registry_add_listener(m_registry, &registryListener, this);
    wl_display_roundtrip(m_display);
    if (!m_screencast) {
        m_error = QStringLiteral("KWin does not offer window capture to this program; run install-permission first");
        return {};
    }
    m_stream = zkde_screencast_unstable_v1_stream_window(m_screencast, windowUuid.toUtf8().constData(),
                                                         ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_EMBEDDED);
    zkde_screencast_stream_unstable_v1_add_listener(m_stream, &streamListener, this);

    QElapsedTimer timer;
    timer.start();
    while (!m_node && timer.elapsed() < timeoutMs) {
        if (!dispatch(100))
            break;
    }
    if (!m_node && m_error.isEmpty())
        m_error = QStringLiteral("KWin did not start the stream");
    return m_node;
}

bool KWinScreencast::dispatch(int timeoutMs)
{
    while (wl_display_prepare_read(m_display) != 0)
        wl_display_dispatch_pending(m_display);
    wl_display_flush(m_display);
    pollfd fd = {wl_display_get_fd(m_display), POLLIN, 0};
    if (poll(&fd, 1, timeoutMs) > 0)
        wl_display_read_events(m_display);
    else
        wl_display_cancel_read(m_display);
    return wl_display_dispatch_pending(m_display) >= 0 && !m_closed;
}

QString KWinScreencast::installPermission()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    QFile file(dir + QStringLiteral("/memorialise-proto.desktop"));
    if (!QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    // KWin compares Exec with the path of the running executable.
    file.write("[Desktop Entry]\nType=Application\nName=Memorialise prototype\nNoDisplay=true\nExec="
               + QCoreApplication::applicationFilePath().toUtf8()
               + "\nX-KDE-Wayland-Interfaces=zkde_screencast_unstable_v1\n");
    file.close();
    for (const QString tool : {"kbuildsycoca6", "kbuildsycoca5"}) {
        if (!QStandardPaths::findExecutable(tool).isEmpty()) {
            QProcess::execute(tool, QStringList());
            break;
        }
    }
    return file.fileName();
}
