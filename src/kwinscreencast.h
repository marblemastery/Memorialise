#pragma once

#include <QString>

#include <cstdint>
#include <optional>

struct wl_display;
struct wl_registry;
struct zkde_screencast_unstable_v1;
struct zkde_screencast_stream_unstable_v1;

// Streams one KWin window to PipeWire without the portal dialog. KWin offers the protocol only to
// executables whose .desktop file asks for it, see installPermission().
class KWinScreencast
{
public:
    KWinScreencast() = default;
    ~KWinScreencast();
    KWinScreencast(const KWinScreencast &) = delete;
    KWinScreencast &operator=(const KWinScreencast &) = delete;

    // Returns the PipeWire node id. On failure error() says why.
    std::optional<uint32_t> start(const QString &windowUuid, int timeoutMs = 5000);
    // Handles pending events. Returns false once the stream has ended.
    bool dispatch(int timeoutMs);
    QString error() const { return m_error; }

    // Writes the .desktop file for this executable and returns its path, or an empty string.
    static QString installPermission();

private:
    friend struct ScreencastEvents;
    wl_display *m_display = nullptr;
    wl_registry *m_registry = nullptr;
    zkde_screencast_unstable_v1 *m_screencast = nullptr;
    zkde_screencast_stream_unstable_v1 *m_stream = nullptr;
    std::optional<uint32_t> m_node;
    bool m_closed = false;
    QString m_error;
};
