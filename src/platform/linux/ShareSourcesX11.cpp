// X11 share sources (LINUX_APP_SPEC 9.10): the window manager's client list
// over xcb, previews from QScreen::grabWindow. On Wayland there is nothing to
// list: Qt's capture asks the desktop portal, which shows its own picker.
#include "platform/ShareSources.h"

#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>

#include <xcb/xcb.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace katsodi {
namespace {

constexpr int maxWindows = 40;

struct Free {
    void operator()(void *pointer) const { std::free(pointer); }
};
template <typename T> using Reply = std::unique_ptr<T, Free>;

/** Our own connection: safe on the worker thread, closed when done. */
class Connection {
public:
    Connection()
    {
        if (QGuiApplication::platformName() == QLatin1StringView("xcb"))
            m_connection = xcb_connect(nullptr, nullptr);
        if (m_connection && xcb_connection_has_error(m_connection)) {
            xcb_disconnect(m_connection);
            m_connection = nullptr;
        }
        if (m_connection)
            m_root = xcb_setup_roots_iterator(xcb_get_setup(m_connection)).data->root;
    }
    ~Connection()
    {
        if (m_connection)
            xcb_disconnect(m_connection);
    }
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;

    explicit operator bool() const { return m_connection != nullptr; }
    xcb_connection_t *get() const { return m_connection; }
    xcb_window_t root() const { return m_root; }

    xcb_atom_t atom(const char *name)
    {
        const auto cookie = xcb_intern_atom(m_connection, 0, uint16_t(std::strlen(name)), name);
        Reply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(m_connection, cookie, nullptr));
        return reply ? reply->atom : XCB_ATOM_NONE;
    }

    /** A property's 32-bit values (window lists, atoms, cardinals). */
    QList<quint32> values(xcb_window_t window, xcb_atom_t property, xcb_atom_t type, quint32 max = 1024)
    {
        QList<quint32> out;
        const auto cookie = xcb_get_property(m_connection, 0, window, property, type, 0, max);
        Reply<xcb_get_property_reply_t> reply(xcb_get_property_reply(m_connection, cookie, nullptr));
        if (!reply || reply->format != 32)
            return out;
        const auto *data = static_cast<const quint32 *>(xcb_get_property_value(reply.get()));
        const int count = xcb_get_property_value_length(reply.get()) / 4;
        for (int i = 0; i < count; ++i)
            out.append(data[i]);
        return out;
    }

    QString text(xcb_window_t window, xcb_atom_t property, xcb_atom_t type)
    {
        const auto cookie = xcb_get_property(m_connection, 0, window, property, type, 0, 256);
        Reply<xcb_get_property_reply_t> reply(xcb_get_property_reply(m_connection, cookie, nullptr));
        if (!reply || reply->format != 8)
            return {};
        return QString::fromUtf8(static_cast<const char *>(xcb_get_property_value(reply.get())),
                                 xcb_get_property_value_length(reply.get()));
    }

private:
    xcb_connection_t *m_connection = nullptr;
    xcb_window_t m_root = 0;
};

struct Atoms {
    xcb_atom_t clientList, active, name, utf8, pid, type, typeNormal, typeDialog, state, hidden, skipTaskbar;
    explicit Atoms(Connection &c)
        : clientList(c.atom("_NET_CLIENT_LIST_STACKING")), active(c.atom("_NET_ACTIVE_WINDOW")),
          name(c.atom("_NET_WM_NAME")), utf8(c.atom("UTF8_STRING")), pid(c.atom("_NET_WM_PID")),
          type(c.atom("_NET_WM_WINDOW_TYPE")), typeNormal(c.atom("_NET_WM_WINDOW_TYPE_NORMAL")),
          typeDialog(c.atom("_NET_WM_WINDOW_TYPE_DIALOG")), state(c.atom("_NET_WM_STATE")),
          hidden(c.atom("_NET_WM_STATE_HIDDEN")), skipTaskbar(c.atom("_NET_WM_STATE_SKIP_TASKBAR"))
    {
    }
};

X11WindowFacts facts(Connection &c, const Atoms &a, xcb_window_t window)
{
    X11WindowFacts out;
    out.title = c.text(window, a.name, a.utf8);
    if (out.title.isEmpty())
        out.title = c.text(window, XCB_ATOM_WM_NAME, XCB_ATOM_STRING);
    const QList<quint32> pid = c.values(window, a.pid, XCB_ATOM_CARDINAL, 1);
    out.process = pid.isEmpty() ? 0 : pid.first();
    const QList<quint32> types = c.values(window, a.type, XCB_ATOM_ATOM, 16);
    out.normalType = types.isEmpty() || types.contains(a.typeNormal) || types.contains(a.typeDialog);
    const QList<quint32> states = c.values(window, a.state, XCB_ATOM_ATOM, 32);
    out.hidden = states.contains(a.hidden);
    out.skipTaskbar = states.contains(a.skipTaskbar);
    Reply<xcb_get_window_attributes_reply_t> attributes(
        xcb_get_window_attributes_reply(c.get(), xcb_get_window_attributes(c.get(), window), nullptr));
    out.viewable = attributes && attributes->map_state == XCB_MAP_STATE_VIEWABLE;
    Reply<xcb_get_geometry_reply_t> geometry(xcb_get_geometry_reply(c.get(), xcb_get_geometry(c.get(), window), nullptr));
    if (geometry) {
        out.width = geometry->width;
        out.height = geometry->height;
    }
    return out;
}

} // namespace

QList<ShareSource> listWindowSources(quint32 excludeProcess)
{
    QList<ShareSource> sources;
    Connection c;
    if (!c)
        return sources; // Wayland: the portal's picker chooses
    const Atoms a(c);
    QList<quint32> windows = c.values(c.root(), a.clientList, XCB_ATOM_WINDOW);
    // Top of the stack first, as Windows lists them.
    std::reverse(windows.begin(), windows.end());
    QScreen *screen = QGuiApplication::primaryScreen();
    for (const quint32 window : std::as_const(windows)) {
        if (sources.size() >= maxWindows)
            break;
        const X11WindowFacts f = facts(c, a, window);
        if (!x11Shareable(f, excludeProcess))
            continue;
        ShareSource source;
        source.kind = ShareSource::Kind::Window;
        source.window = quintptr(window);
        source.title = f.title.left(200);
        source.minimized = f.hidden;
        // A preview from the X server (a minimized window has none).
        if (screen && !f.hidden)
            source.preview = screen->grabWindow(WId(window)).toImage().scaled(480, 270, Qt::KeepAspectRatio,
                                                                               Qt::SmoothTransformation);
        sources.append(source);
    }
    return sources;
}

quint32 windowProcess(quintptr window)
{
    Connection c;
    if (!c)
        return 0;
    const QList<quint32> pid = c.values(xcb_window_t(window), c.atom("_NET_WM_PID"), XCB_ATOM_CARDINAL, 1);
    return pid.isEmpty() ? 0 : pid.first();
}

std::optional<ShareSource> foregroundWindowSource(quint32 excludeProcess)
{
    Connection c;
    if (!c)
        return std::nullopt;
    const Atoms a(c);
    const QList<quint32> active = c.values(c.root(), a.active, XCB_ATOM_WINDOW, 1);
    if (active.isEmpty() || active.first() == 0)
        return std::nullopt;
    const X11WindowFacts f = facts(c, a, active.first());
    if (!x11Shareable(f, excludeProcess))
        return std::nullopt;
    ShareSource source;
    source.kind = ShareSource::Kind::Window;
    source.window = quintptr(active.first());
    source.title = f.title.left(200);
    return source;
}

} // namespace katsodi
