#pragma once

#include "presentation/HelperChannel.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>
#include <QRectF>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include <memory>

class QQmlEngine;
class QQuickItem;
class QQuickWindow;
class QQuickWebEngineProfile;
class QWebEngineUrlRequestInterceptor;

namespace katsodi {

/**
 * The provider player on Linux (LINUX_APP_SPEC section 9.7): Qt WebEngine
 * inside the app, drawn as an item of the room's stage. Wayland lets no
 * other process draw into our window, so the WebView2 helper's job is done
 * here, speaking the helper's own line protocol (HelperChannel) so that
 * PlayerController and MusicPlayerController keep every rule.
 *
 * Isolation, as the helper enforces it (section 9.7.4):
 * - only the API origin's player page may be the top document (service
 *   mode: any public https page, never this computer's network);
 * - new windows become an "external" event (https, user-initiated only);
 * - every permission is denied, downloads are cancelled, certificate errors
 *   refused, JavaScript dialogs and context menus suppressed;
 * - no file access: file:, qrc: and other local schemes are blocked, and
 *   plain http is blocked except the loopback player page in development;
 * - no Katsodi token or account data reaches the page: commands carry
 *   source addresses, positions and volume only; no QWebChannel exists;
 * - the profile lives in a throwaway folder in $XDG_RUNTIME_DIR, removed
 *   when the player stops; folders of killed processes are swept at start
 *   (service mode keeps the person's own sign-ins until Settings removes them).
 */
class WebPlayerChannel : public HelperChannel {
    Q_OBJECT
public:
    explicit WebPlayerChannel(QObject *parent = nullptr);
    ~WebPlayerChannel() override;

    /** The engine that creates the player items (set once by main). */
    static void setEngine(QQmlEngine *engine);
    /** Profile folders of players that were killed, removed (called once at start). */
    static void sweepStaleProfiles();
    /** Where service mode keeps the person's own sign-ins. */
    static QString accountsFolder();

    void start(const QStringList &arguments, const QProcessEnvironment &environment) override;
    bool running() const override { return m_running; }
    void write(const QByteArray &line) override;
    void closeInput() override;
    void kill() override { closeInput(); }
    void stopNow() override;
    void attachItem(QObject *item) override;

    // Called by WebPlayerView.qml.
    Q_INVOKABLE bool allowNavigation(const QUrl &url, bool mainFrame) const;
    Q_INVOKABLE void newWindow(const QUrl &url, bool userInitiated);
    Q_INVOKABLE void fullScreen(bool on);
    Q_INVOKABLE void loadFinished(bool ok, bool stopped, int errorCode);
    Q_INVOKABLE void rendererGone(int status);
    Q_INVOKABLE void scriptResult(int id, const QVariant &result);

private:
    void emitLine(const QJsonObject &event);
    void handle(const QJsonObject &command);
    void run(const QString &script, std::function<void(const QVariant &)> done = {});
    void load(const QJsonObject &command);
    void poll();
    void press(double x, double y);
    void place();
    void navigate(const QUrl &url);
    void tearDown();
    QQuickWindow *findWindow(quintptr id) const;
    bool isPage(const QUrl &url) const;

    bool m_running = false;
    bool m_closing = false;
    QString m_mode; // "", "music" or "service"
    QUrl m_page;
    QString m_profileFolder;
    bool m_keepProfile = false;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_attached;
    QMetaObject::Connection m_attachedGone;
    QQuickItem *m_root = nullptr;
    QQuickWebEngineProfile *m_profile = nullptr;
    std::unique_ptr<QWebEngineUrlRequestInterceptor> m_interceptor;
    QTimer m_poll;
    QByteArray m_buffer;
    bool m_pageReady = false;
    QJsonObject m_pendingLoad;
    QString m_lastState;
    qint64 m_serviceGeneration = 0;
    QRectF m_bounds;
    bool m_visible = false;
    int m_radius = 0;
    int m_nextScript = 1;
    QHash<int, std::function<void(const QVariant &)>> m_callbacks;
};

} // namespace katsodi
