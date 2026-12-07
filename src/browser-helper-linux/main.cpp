// katsodi-browser: the shared browser's host process on Linux
// (LINUX_APP_SPEC 9.9). Speaks the Windows helper's browser-mode protocol
// over stdin/stdout, so BrowserController and the screen engine are the same
// on both systems:
//
//   commands  screencast{fps,maxWidth,maxHeight}, navigate{url}, back,
//             forward, reload, newTab{url}, selectTab{id}, closeTab{id},
//             input{type,action,...}; geometry and visible are accepted and
//             ignored (the host sees the frames, like everyone else)
//   events    started, process{pid}, frame{jpeg}, nav{...}, tabs{...},
//             blocker{ok}, error{code}
//
// Pages render off screen: Qt WebEngine in a QQuickWindow driven by
// QQuickRenderControl into an OpenGL framebuffer, read back at most `fps`
// times a second and only when the scene changed, sent as JPEG. Input is
// synthesized into that window. The network rules are the Windows helper's
// (HelperPolicy): any public http(s) site, never this computer's network,
// never the known ad networks. The Chromium sandbox stays on.
#include "provider-helper/HelperPolicy.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickGraphicsDevice>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QWebEngineExtensionInfo>
#include <QWebEngineExtensionManager>
#include <QWebEngineUrlRequestInterceptor>
#include <QWheelEvent>
#include <QtWebEngineQuick/QQuickWebEngineDownloadRequest>
#include <QtWebEngineQuick/QQuickWebEngineProfile>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <unistd.h>

using namespace katsodi::helper;

namespace {

void emitLine(const QJsonObject &event)
{
    const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

/** Every request a page makes: public web only, no ad networks. */
class Interceptor : public QWebEngineUrlRequestInterceptor {
public:
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;
    void interceptRequest(QWebEngineUrlRequestInfo &info) override
    {
        const QUrl url = info.requestUrl();
        const QString scheme = url.scheme();
        if (scheme == QLatin1StringView("data") || scheme == QLatin1StringView("blob"))
            return;
        const bool web = scheme == QLatin1StringView("http") || scheme == QLatin1StringView("https")
                         || scheme == QLatin1StringView("ws") || scheme == QLatin1StringView("wss");
        if (!web || privateHost(url.host()) || adHost(url.host()))
            info.block(true);
    }
};

// One tab's QML (defined at the end of this file: moc does not read raw strings).
extern const char *const tabQml;

class Browser : public QObject {
    Q_OBJECT
public:
    explicit Browser(QString origin) : m_origin(std::move(origin)) {}
    ~Browser() override
    {
        // Pages first, then the profile, then its folder: nothing of the
        // session stays on disk.
        m_frameTimer.stop();
        for (const Tab &tab : std::as_const(m_tabs))
            delete tab.item.data();
        m_tabs.clear();
        m_component.reset();
        m_engine.reset();
        delete m_profile;
        m_profile = nullptr;
        if (m_storage) {
            const QString path = m_storage->path();
            m_storage.reset();
            QDir(path).removeRecursively();
        }
    }

    bool start()
    {
        // The scene: rendered by us into an OpenGL framebuffer.
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        m_context = std::make_unique<QOpenGLContext>();
        m_context->setShareContext(QOpenGLContext::globalShareContext());
        if (!m_context->create())
            return fail(QStringLiteral("gl"));
        m_surface = std::make_unique<QOffscreenSurface>();
        m_surface->setFormat(m_context->format());
        m_surface->create();
        m_control = std::make_unique<QQuickRenderControl>();
        m_window = std::make_unique<QQuickWindow>(m_control.get());
        m_window->setGraphicsDevice(QQuickGraphicsDevice::fromOpenGLContext(m_context.get()));
        if (!m_context->makeCurrent(m_surface.get()) || !m_control->initialize())
            return fail(QStringLiteral("gl"));
        connect(m_control.get(), &QQuickRenderControl::renderRequested, this, [this] { m_dirty = true; });
        connect(m_control.get(), &QQuickRenderControl::sceneChanged, this, [this] { m_dirty = m_polish = true; });

        // The profile: everything in a private folder removed at exit.
        m_storage = std::make_unique<QTemporaryDir>(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                                                    + QStringLiteral("/katsodi-browser-XXXXXX"));
        if (!m_storage->isValid())
            return fail(QStringLiteral("profile"));
        QFile::setPermissions(m_storage->path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        m_profile = new QQuickWebEngineProfile(QStringLiteral("shared-browser"), this);
        m_profile->setPersistentStoragePath(m_storage->filePath(QStringLiteral("storage")));
        m_profile->setCachePath(m_storage->filePath(QStringLiteral("cache")));
        m_profile->setPersistentCookiesPolicy(QQuickWebEngineProfile::NoPersistentCookies);
        m_profile->setPersistentPermissionsPolicy(QQuickWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
        m_profile->setSpellCheckEnabled(false);
        m_profile->setUrlRequestInterceptor(new Interceptor(m_profile));
        connect(m_profile, &QQuickWebEngineProfile::downloadRequested, this,
                [](QQuickWebEngineDownloadRequest *download) { download->cancel(); });
        loadBlocker();

        m_engine = std::make_unique<QQmlEngine>();
        m_engine->rootContext()->setContextProperty(QStringLiteral("host"), this);
        m_component = std::make_unique<QQmlComponent>(m_engine.get());
        m_component->setData(tabQml, QUrl(QStringLiteral("qrc:/katsodi-browser/Tab.qml")));
        if (m_component->isError())
            return fail(QStringLiteral("qml"));

        resize(QSize(1280, 720));
        QFocusEvent focus(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(m_window.get(), &focus);

        m_frameTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_frameTimer, &QTimer::timeout, this, &Browser::renderFrame);
        m_frameTimer.start(1000 / 15);
        emitLine({{"ev", "process"}, {"pid", qint64(QCoreApplication::applicationPid())}});
        emitLine({{"ev", "started"}});
        return true;
    }

    void handle(const QJsonObject &command)
    {
        const QString op = command.value(QLatin1StringView("op")).toString();
        if (op == QLatin1StringView("screencast")) {
            const int fps = std::clamp(command.value(QLatin1StringView("fps")).toInt(15), 5, 30);
            const int width = std::clamp(command.value(QLatin1StringView("maxWidth")).toInt(1280), 320, 1920);
            const int height = std::clamp(command.value(QLatin1StringView("maxHeight")).toInt(720), 180, 1080);
            m_frameTimer.start(1000 / fps);
            resize(QSize(width & ~1, height & ~1));
        } else if (op == QLatin1StringView("navigate")) {
            navigate(command.value(QLatin1StringView("url")).toString());
        } else if (op == QLatin1StringView("newTab")) {
            openTab(command.value(QLatin1StringView("url")).toString());
        } else if (op == QLatin1StringView("selectTab")) {
            selectTab(command.value(QLatin1StringView("id")).toInt());
        } else if (op == QLatin1StringView("closeTab")) {
            closeTab(command.value(QLatin1StringView("id")).toInt());
        } else if (op == QLatin1StringView("back")) {
            QMetaObject::invokeMethod(active(), "goBack");
        } else if (op == QLatin1StringView("forward")) {
            QMetaObject::invokeMethod(active(), "goForward");
        } else if (op == QLatin1StringView("reload")) {
            QMetaObject::invokeMethod(active(), "reload");
        } else if (op == QLatin1StringView("input")) {
            input(command);
        }
        // geometry, visible: the Windows helper's window; nothing to do here.
    }

    Q_INVOKABLE bool allowNavigation(const QString &address) const
    {
        const QUrl url(address);
        if (url.scheme() == QLatin1StringView("about") || url.scheme() == QLatin1StringView("data"))
            return true;
        return browsable(url) && !adHost(url.host());
    }

    Q_INVOKABLE void openTab(const QString &address)
    {
        if (m_tabs.size() >= 8) {
            navigate(address);
            return;
        }
        const QUrl url = QUrl::fromUserInput(address.trimmed());
        if (address.size() > 2048 || !browsable(url) || adHost(url.host()))
            return;
        const int id = ++m_lastId;
        auto *item = qobject_cast<QQuickItem *>(m_component->createWithInitialProperties(
            {{QStringLiteral("host"), QVariant::fromValue<QObject *>(this)},
             {QStringLiteral("tabId"), id},
             {QStringLiteral("profile"), QVariant::fromValue<QObject *>(m_profile)}}));
        if (!item) {
            fail(QStringLiteral("qml"), false);
            return;
        }
        item->setParentItem(m_window->contentItem());
        item->setSize(m_size);
        m_tabs.append({id, item});
        item->setProperty("url", url);
        selectTab(id);
    }

    Q_INVOKABLE void changed(int id)
    {
        Q_UNUSED(id)
        // Coalesced: one nav and one tabs line per burst of page events.
        if (!m_reportPending) {
            m_reportPending = true;
            QTimer::singleShot(100, this, [this] {
                m_reportPending = false;
                report();
            });
        }
    }

private:
    struct Tab {
        int id;
        QPointer<QQuickItem> item;
    };

    bool fail(const QString &code, bool quit = true)
    {
        emitLine({{"ev", "error"}, {"code", code}});
        if (quit)
            QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(1); });
        return false;
    }

    QQuickItem *active() const
    {
        for (const Tab &tab : m_tabs)
            if (tab.id == m_activeId)
                return tab.item;
        return nullptr;
    }

    void navigate(const QString &address)
    {
        const QUrl url = QUrl::fromUserInput(address.trimmed());
        if (address.size() > 2048 || !browsable(url) || adHost(url.host()))
            return;
        if (QQuickItem *view = active())
            view->setProperty("url", url);
        else
            openTab(address);
    }

    void selectTab(int id)
    {
        bool found = false;
        for (const Tab &tab : std::as_const(m_tabs))
            found = found || tab.id == id;
        if (!found)
            return;
        m_activeId = id;
        for (const Tab &tab : std::as_const(m_tabs))
            if (tab.item) {
                tab.item->setVisible(tab.id == id);
                if (tab.id == id)
                    tab.item->forceActiveFocus();
            }
        m_dirty = true;
        report();
    }

    void closeTab(int id)
    {
        const auto it = std::find_if(m_tabs.begin(), m_tabs.end(), [id](const Tab &tab) { return tab.id == id; });
        if (it == m_tabs.end() || m_tabs.size() == 1)
            return; // the last tab stays (as on Windows)
        const int index = int(it - m_tabs.begin());
        if (it->item)
            it->item->deleteLater();
        m_tabs.erase(it);
        if (id == m_activeId)
            selectTab(m_tabs.at(std::min(index, int(m_tabs.size()) - 1)).id);
        else
            report();
    }

    void report()
    {
        QJsonArray list;
        for (const Tab &tab : std::as_const(m_tabs))
            if (tab.item)
                list.append(QJsonObject{{"id", tab.id},
                                        {"url", tab.item->property("url").toUrl().toString().left(2048)},
                                        {"title", tab.item->property("title").toString().left(200)},
                                        {"active", tab.id == m_activeId}});
        emitLine({{"ev", "tabs"}, {"tabs", list}});
        if (QQuickItem *view = active()) {
            const QJsonObject nav{{"ev", "nav"},
                                  {"url", view->property("url").toUrl().toString().left(2048)},
                                  {"title", view->property("title").toString().left(200)},
                                  {"canBack", view->property("canGoBack").toBool()},
                                  {"canForward", view->property("canGoForward").toBool()}};
            if (nav != m_lastNav) {
                m_lastNav = nav;
                emitLine(nav);
            }
        }
    }

    void resize(const QSize &size)
    {
        if (size == m_size)
            return;
        m_size = size;
        m_context->makeCurrent(m_surface.get());
        m_fbo = std::make_unique<QOpenGLFramebufferObject>(size, QOpenGLFramebufferObject::CombinedDepthStencil);
        m_window->setRenderTarget(QQuickRenderTarget::fromOpenGLTexture(m_fbo->texture(), size));
        m_window->setGeometry(0, 0, size.width(), size.height());
        m_window->contentItem()->setSize(size);
        for (const Tab &tab : std::as_const(m_tabs))
            if (tab.item)
                tab.item->setSize(size);
        m_dirty = m_polish = true;
    }

    /** One frame when the scene changed, as JPEG, plus the frame-rate probe. */
    void renderFrame()
    {
        if (!m_dirty || !m_fbo)
            return;
        m_dirty = false;
        QElapsedTimer cost;
        cost.start();
        m_context->makeCurrent(m_surface.get());
        if (std::exchange(m_polish, false))
            m_control->polishItems();
        m_control->beginFrame();
        m_control->sync();
        m_control->render();
        m_control->endFrame();
        const QImage image = m_fbo->toImage();
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        image.convertToFormat(QImage::Format_RGB888).save(&buffer, "JPEG", 70);
        // As the Windows helper writes it, so the client's fast path applies.
        const QByteArray line = QByteArrayLiteral("{\"ev\":\"frame\",\"jpeg\":\"") + jpeg.toBase64() + "\"}\n";
        std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
        std::fflush(stdout);
        // A-7: the first 30 frames decide whether this computer can host.
        if (m_costs.size() < 30) {
            m_costs.append(cost.elapsed());
            if (m_costs.size() == 30) {
                QList<qint64> sorted = m_costs;
                std::sort(sorted.begin(), sorted.end());
                if (sorted.at(15) > 66)
                    fail(QStringLiteral("tooSlow"));
            }
        }
    }

    void input(const QJsonObject &command)
    {
        QQuickItem *view = active();
        if (!view || m_size.isEmpty())
            return;
        const QString type = command.value(QLatin1StringView("type")).toString();
        const QString action = command.value(QLatin1StringView("action")).toString();
        if (type == QLatin1StringView("mouse")) {
            const double x = command.value(QLatin1StringView("x")).toDouble(-1);
            const double y = command.value(QLatin1StringView("y")).toDouble(-1);
            if (x < 0 || x > 1 || y < 0 || y > 1)
                return;
            const QPointF point(x * m_size.width(), y * m_size.height());
            const QString name = command.value(QLatin1StringView("button")).toString();
            const Qt::MouseButton button = name == QLatin1StringView("right")    ? Qt::RightButton
                                           : name == QLatin1StringView("middle") ? Qt::MiddleButton
                                                                                 : Qt::LeftButton;
            if (action == QLatin1StringView("wheel")) {
                const QPoint delta(-qBound(-2000, command.value(QLatin1StringView("dx")).toInt(), 2000),
                                   -qBound(-2000, command.value(QLatin1StringView("dy")).toInt(), 2000));
                QWheelEvent wheel(point, point, QPoint(), delta, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(m_window.get(), &wheel);
            } else if (action == QLatin1StringView("move")) {
                QMouseEvent move(QEvent::MouseMove, point, point, Qt::NoButton, m_buttons, Qt::NoModifier);
                QCoreApplication::sendEvent(m_window.get(), &move);
            } else if (action == QLatin1StringView("down") || action == QLatin1StringView("up")) {
                const bool down = action == QLatin1StringView("down");
                m_buttons = down ? (m_buttons | button) : (m_buttons & ~button);
                QMouseEvent press(down ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, point, point, button,
                                  m_buttons, Qt::NoModifier);
                QCoreApplication::sendEvent(m_window.get(), &press);
            }
        } else if (type == QLatin1StringView("key")) {
            const QString key = command.value(QLatin1StringView("key")).toString().left(24);
            const int modifiers = command.value(QLatin1StringView("modifiers")).toInt() & 0xF;
            if (action != QLatin1StringView("down") && action != QLatin1StringView("up"))
                return;
            // The Windows helper's filter: Alt and Meta never; Ctrl only for
            // editing within the page. The host's clipboard, print and save
            // stay out of reach.
            if (modifiers & (1 | 4))
                return;
            if (modifiers & 2) {
                static const QStringList allowed{"a", "z", "y", "ArrowLeft", "ArrowRight", "Backspace", "Delete"};
                if (!allowed.contains(key, Qt::CaseInsensitive))
                    return;
            }
            static const QHash<QString, int> keys{
                {"Enter", Qt::Key_Return}, {"Backspace", Qt::Key_Backspace}, {"Tab", Qt::Key_Tab},
                {"Escape", Qt::Key_Escape}, {"Delete", Qt::Key_Delete}, {"ArrowLeft", Qt::Key_Left},
                {"ArrowUp", Qt::Key_Up}, {"ArrowRight", Qt::Key_Right}, {"ArrowDown", Qt::Key_Down},
                {"Home", Qt::Key_Home}, {"End", Qt::Key_End}, {"PageUp", Qt::Key_PageUp}, {"PageDown", Qt::Key_PageDown}};
            int code = keys.value(key, 0);
            if (!code && key.size() == 1 && key.at(0).isLetter())
                code = Qt::Key_A + (key.at(0).toLower().unicode() - u'a');
            if (!code)
                return;
            const Qt::KeyboardModifiers mods = (modifiers & 2 ? Qt::ControlModifier : Qt::NoModifier)
                                               | (modifiers & 8 ? Qt::ShiftModifier : Qt::NoModifier);
            const QString text = code == Qt::Key_Return && action == QLatin1StringView("down") ? QStringLiteral("\r")
                                                                                               : QString();
            QKeyEvent event(action == QLatin1StringView("down") ? QEvent::KeyPress : QEvent::KeyRelease, code, mods, text);
            QCoreApplication::sendEvent(m_window.get(), &event);
        } else if (type == QLatin1StringView("text")) {
            // Any language: committed as an input-method string.
            const QString text = command.value(QLatin1StringView("text")).toString();
            if (text.isEmpty() || text.size() > 64)
                return;
            QInputMethodEvent event;
            event.setCommitString(text);
            if (QQuickItem *focus = m_window->activeFocusItem())
                QCoreApplication::sendEvent(focus, &event);
        }
    }

    /** uBlock Origin Lite next to us (decision D-5), as on Windows. */
    void loadBlocker()
    {
        const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/extensions/ubolite");
        QWebEngineExtensionManager *manager = m_profile->extensionManager();
        if (!manager || !QFile::exists(path + QStringLiteral("/manifest.json"))) {
            emitLine({{"ev", "blocker"}, {"ok", false}, {"reason", "absent"}});
            return;
        }
        connect(manager, &QWebEngineExtensionManager::loadFinished, this, [](const QWebEngineExtensionInfo &info) {
            emitLine({{"ev", "blocker"}, {"ok", info.isLoaded() && info.error().isEmpty()}});
        });
        manager->loadExtension(path);
    }

    QString m_origin;
    std::unique_ptr<QOpenGLContext> m_context;
    std::unique_ptr<QOffscreenSurface> m_surface;
    std::unique_ptr<QQuickRenderControl> m_control;
    std::unique_ptr<QQuickWindow> m_window;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;
    std::unique_ptr<QTemporaryDir> m_storage;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQmlComponent> m_component;
    QQuickWebEngineProfile *m_profile = nullptr;
    QList<Tab> m_tabs;
    int m_lastId = 0;
    int m_activeId = 0;
    QSize m_size;
    QTimer m_frameTimer;
    bool m_dirty = true;
    bool m_polish = true;
    bool m_reportPending = false;
    Qt::MouseButtons m_buttons;
    QJsonObject m_lastNav;
    QList<qint64> m_costs;
};

} // namespace

int main(int argc, char *argv[])
{
    // Media without a click (the room starts it); the sandbox always on.
    QByteArray flags = "--autoplay-policy=no-user-gesture-required";
    if (qEnvironmentVariableIntValue("KATSODI_PLAYER_LOW") == 1)
        flags += " --renderer-process-limit=2";
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
    qunsetenv("QTWEBENGINE_REMOTE_DEBUGGING");
    qunsetenv("QTWEBENGINE_DISABLE_SANDBOX");
    // Nothing is shown: the scene renders through QQuickRenderControl into
    // our own framebuffer, never as a window of the desktop.
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("katsodi-browser"));

    const QStringList arguments = QCoreApplication::arguments();
    const int origin = int(arguments.indexOf(QStringLiteral("--origin")));
    const QUrl originUrl = origin > 0 && origin + 1 < arguments.size() ? QUrl(arguments.at(origin + 1)) : QUrl();
    if (!acceptableOrigin(originUrl)) {
        emitLine({{"ev", "error"}, {"code", "origin"}});
        return 2;
    }
    Browser browser(originUrl.toString());
    if (!browser.start())
        return 1;

    // Commands, one JSON object per line; stdin closing means quit.
    QSocketNotifier notifier(STDIN_FILENO, QSocketNotifier::Read);
    QByteArray buffer;
    QObject::connect(&notifier, &QSocketNotifier::activated, &app, [&] {
        char chunk[16384];
        const ssize_t got = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (got <= 0) {
            notifier.setEnabled(false);
            QCoreApplication::quit();
            return;
        }
        buffer.append(chunk, got);
        qsizetype end;
        while ((end = buffer.indexOf('\n')) >= 0) {
            const QByteArray line = buffer.left(end);
            buffer.remove(0, end + 1);
            if (line.size() <= maxLine)
                browser.handle(QJsonDocument::fromJson(line).object());
        }
        if (buffer.size() > maxLine)
            buffer.clear();
    });
    return QGuiApplication::exec();
}

#include "main.moc"

namespace {
// One tab: a WebEngineView with the shared browser's settings. Dialogs,
// downloads, permissions and certificate errors are refused; a new window
// becomes a new tab (the host decides).
extern const char *const tabQml;
const char *const tabQml = R"QML(
import QtQuick
import QtWebEngine

WebEngineView {
    id: view
    required property var host
    required property int tabId
    settings.javascriptCanOpenWindows: true
    settings.localContentCanAccessFileUrls: false
    settings.localContentCanAccessRemoteUrls: false
    settings.errorPageEnabled: true
    settings.pluginsEnabled: false
    settings.playbackRequiresUserGesture: false
    settings.screenCaptureEnabled: false
    settings.webRTCPublicInterfacesOnly: true
    settings.dnsPrefetchEnabled: false
    settings.pdfViewerEnabled: false
    onNavigationRequested: (request) => {
        if (!host.allowNavigation(request.url.toString()))
            request.reject()
    }
    onNewWindowRequested: (request) => host.openTab(request.requestedUrl.toString())
    onPermissionRequested: (permission) => permission.deny()
    onCertificateError: (error) => error.rejectCertificate()
    onJavaScriptDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
    onFileDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
    onColorDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
    onAuthenticationDialogRequested: (request) => { request.accepted = true; request.dialogReject() }
    onContextMenuRequested: (request) => { request.accepted = true }
    onFullScreenRequested: (request) => request.accept()
    onUrlChanged: host.changed(tabId)
    onTitleChanged: host.changed(tabId)
    onLoadingChanged: host.changed(tabId)
}
)QML";
} // namespace
