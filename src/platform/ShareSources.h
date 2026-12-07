#pragma once
#include <optional>

#include <QImage>
#include <QList>
#include <QString>

namespace katsodi {

/**
 * What the presenter can share, as Discord's picker shows it: top-level
 * application windows (visible, titled, not tool windows, not cloaked, not
 * this application's own) and whole screens, each with a small preview and
 * the application's icon. Previews stay on this computer: they are shown in
 * the picker only and never sent anywhere.
 */
struct ShareSource {
    enum class Kind { Window, Screen };
    Kind kind = Kind::Window;
    quintptr window = 0; // HWND for windows
    int screen = -1;     // index in QGuiApplication::screens() for screens
    QString title;
    QImage preview;      // at most 480×270
    QImage icon;         // 32×32, may be null
    bool minimized = false;
};

/** Lists shareable windows with previews. Safe to call on a worker thread. */
QList<ShareSource> listWindowSources(quint32 excludeProcess);

/** The process that owns a window (0 when unknown). */
quint32 windowProcess(quintptr window);

/**
 * The window in front, as a share source (its title, no preview), unless it
 * belongs to `excludeProcess` (Katsodi itself) or there is none.
 */
std::optional<ShareSource> foregroundWindowSource(quint32 excludeProcess);

/** What the X11 picker knows of a top-level window (LINUX_APP_SPEC 9.10). */
struct X11WindowFacts {
    QString title;
    quint32 process = 0;
    bool viewable = false;    // mapped (or minimized: still listed, marked)
    bool hidden = false;      // _NET_WM_STATE_HIDDEN (minimized)
    bool normalType = true;   // _NET_WM_WINDOW_TYPE absent or _NORMAL / _DIALOG
    bool skipTaskbar = false; // _NET_WM_STATE_SKIP_TASKBAR
    int width = 0;
    int height = 0;
};
/** The X11 rule, kept apart so the unit tests check it on any system. */
bool x11Shareable(const X11WindowFacts &window, quint32 excludeProcess);

} // namespace katsodi
