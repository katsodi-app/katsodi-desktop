#include "platform/linux/WebPlayerChannel.h"

#include "provider-helper/HelperPolicy.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QThread>
#include <QWebEngineUrlRequestInterceptor>
#include <QtWebEngineQuick/QQuickWebEngineDownloadRequest>
#include <QtWebEngineQuick/QQuickWebEngineProfile>

#include <cerrno>
#include <csignal>
#include <unistd.h>

namespace katsodi {
namespace {

QPointer<QQmlEngine> s_engine;
int s_profileCount = 0;

using namespace katsodi::helper;

/** $XDG_RUNTIME_DIR (tmpfs, this user only), else the temp folder. */
QString runtimeFolder()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QFileInfo info(runtime);
    return !runtime.isEmpty() && info.isDir() && info.isWritable() ? runtime : QDir::tempPath();
}

bool processAlive(qint64 pid)
{
    return pid > 0 && (::kill(pid_t(pid), 0) == 0 || errno == EPERM);
}

/**
 * Requests the page may make. Runs on Qt WebEngine's IO thread: pure checks only.
 * - player and music: no plain http (except the loopback player page in
 *   development) and no local schemes;
 * - service: https (and wss) off this computer's network only.
 */
class Interceptor : public QWebEngineUrlRequestInterceptor {
public:
    Interceptor(QUrl page, bool service) : m_page(std::move(page)), m_service(service) {}

    void interceptRequest(QWebEngineUrlRequestInfo &info) override
    {
        const QUrl url = info.requestUrl();
        const QString scheme = url.scheme();
        if (scheme == QLatin1StringView("data") || scheme == QLatin1StringView("blob"))
            return;
        if (m_service) {
            if ((scheme == QLatin1StringView("https") || scheme == QLatin1StringView("wss")) && !privateHost(url.host()))
                return;
            info.block(true);
            return;
        }
        if (scheme == QLatin1StringView("https") || scheme == QLatin1StringView("wss"))
            return;
        if (scheme == QLatin1StringView("http")
            && url.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment) == m_page)
            return;
        info.block(true);
    }

private:
    const QUrl m_page;
    const bool m_service;
};

} // namespace

WebPlayerChannel::WebPlayerChannel(QObject *parent) : HelperChannel(parent)
{
    m_poll.setInterval(500);
    connect(&m_poll, &QTimer::timeout, this, &WebPlayerChannel::poll);
}

WebPlayerChannel::~WebPlayerChannel()
{
    tearDown();
}

void WebPlayerChannel::setEngine(QQmlEngine *engine)
{
    s_engine = engine;
}

QString WebPlayerChannel::accountsFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Katsodi/accounts");
}

void WebPlayerChannel::sweepStaleProfiles()
{
    // Profiles of players whose process was killed (not closed).
    const QDir folder(runtimeFolder());
    for (const QFileInfo &stale : folder.entryInfoList({QStringLiteral("katsodi-player-*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const qint64 pid = stale.fileName().section(u'-', 2, 2).toLongLong(&ok);
        if (!ok || (pid != QCoreApplication::applicationPid() && processAlive(pid)))
            continue;
        QDir(stale.absoluteFilePath()).removeRecursively();
    }
}

QQuickWindow *WebPlayerChannel::findWindow(quintptr id) const
{
    for (QWindow *window : QGuiApplication::topLevelWindows())
        if (quintptr(window->winId()) == id)
            if (auto *quick = qobject_cast<QQuickWindow *>(window))
                return quick;
    return nullptr;
}

void WebPlayerChannel::start(const QStringList &arguments, const QProcessEnvironment &environment)
{
    if (m_running)
        return;
    QUrl origin;
    quintptr parent = 0;
    for (qsizetype i = 0; i + 1 < arguments.size(); i += 2) {
        if (arguments[i] == QLatin1StringView("--origin"))
            origin = QUrl(arguments[i + 1]);
        else if (arguments[i] == QLatin1StringView("--parent"))
            parent = quintptr(arguments[i + 1].toULongLong());
        else if (arguments[i] == QLatin1StringView("--mode"))
            m_mode = arguments[i + 1];
    }
    Q_UNUSED(environment) // low-resource Chromium flags are set once, before Qt WebEngine starts (main.cpp)
    m_window = findWindow(parent);
    if (!acceptableOrigin(origin) || !m_window || !s_engine
        || (m_mode != QLatin1StringView("music") && m_mode != QLatin1StringView("service") && !m_mode.isEmpty())) {
        QTimer::singleShot(0, this, &HelperChannel::failedToStart);
        return;
    }
    m_page = origin;
    m_page.setPath(QStringLiteral("/api/native/v1/player"));
    const bool service = m_mode == QLatin1StringView("service");

    // A throwaway folder (0700) unless service mode keeps the sign-ins.
    m_keepProfile = service;
    m_profileFolder = service ? accountsFolder()
                              : runtimeFolder() + QStringLiteral("/katsodi-player-%1-%2")
                                                      .arg(QCoreApplication::applicationPid())
                                                      .arg(++s_profileCount);
    QDir().mkpath(m_profileFolder);
    QFile::setPermissions(m_profileFolder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    // An ordinary disk profile, not off the record: off-the-record pages
    // refuse third-party cookies, which VK's robot check needs (measured on
    // Windows). Privacy is the throwaway folder.
    const QString storage = service ? QStringLiteral("katsodi-accounts") : QFileInfo(m_profileFolder).fileName();
    m_profile = new QQuickWebEngineProfile(storage, this);
    m_profile->setPersistentStoragePath(m_profileFolder + QStringLiteral("/storage"));
    m_profile->setCachePath(m_profileFolder + QStringLiteral("/cache"));
    m_profile->setPersistentCookiesPolicy(service ? QQuickWebEngineProfile::AllowPersistentCookies
                                                  : QQuickWebEngineProfile::NoPersistentCookies);
    m_profile->setPersistentPermissionsPolicy(QQuickWebEngineProfile::PersistentPermissionsPolicy::StoreInMemory);
    m_profile->setHttpCacheType(QQuickWebEngineProfile::DiskHttpCache);
    m_profile->setHttpCacheMaximumSize(64 * 1024 * 1024);
    m_profile->setPushServiceEnabled(false);
    m_profile->setSpellCheckEnabled(false);
    m_interceptor = std::make_unique<Interceptor>(m_page, service);
    m_profile->setUrlRequestInterceptor(m_interceptor.get());
    // Downloads never start.
    connect(m_profile, &QQuickWebEngineProfile::downloadRequested, this,
            [](QQuickWebEngineDownloadRequest *download) { download->cancel(); });

    QVariantList scripts;
    if (service)
        scripts.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("katsodi-service")},
                                   {QStringLiteral("source"), serviceScript()},
                                   {QStringLiteral("subFrames"), true}});
    else
        scripts.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("katsodi-frame")},
                                   {QStringLiteral("source"), frameScript()},
                                   {QStringLiteral("subFrames"), true}});

    QQmlComponent component(s_engine);
    component.loadFromModule("Katsodi.Ui", "WebPlayerView");
    QObject *created = component.createWithInitialProperties(
        {{QStringLiteral("host"), QVariant::fromValue<QObject *>(this)},
         {QStringLiteral("profile"), QVariant::fromValue<QObject *>(m_profile)},
         {QStringLiteral("scripts"), scripts},
         {QStringLiteral("startUrl"), service ? QUrl() : m_page}});
    m_root = qobject_cast<QQuickItem *>(created);
    if (!m_root) {
        qWarning("katsodi: the player view could not be created: %s", qPrintable(component.errorString()));
        delete created;
        tearDown();
        QTimer::singleShot(0, this, &HelperChannel::failedToStart);
        return;
    }
    // The picture belongs to the window until a stage hands over its item.
    m_root->setParentItem(m_window->contentItem());
    m_root->setVisible(false);
    m_root->setSize(QSizeF(1, 1));
    if (m_mode != QLatin1StringView("music") && m_attached)
        attachItem(m_attached);
    QMetaObject::invokeMethod(m_root, "begin");
    m_running = true;
    m_pageReady = service; // no player page: the first load names the service's own page
    m_poll.start();
    emitLine({{QStringLiteral("ev"), QStringLiteral("started")}});
    const QByteArray waiting = std::exchange(m_buffer, {});
    for (const QByteArray &line : waiting.split('\n'))
        if (!line.isEmpty())
            handle(QJsonDocument::fromJson(line).object());
}

void WebPlayerChannel::attachItem(QObject *item)
{
    auto *quick = qobject_cast<QQuickItem *>(item);
    if (quick && quick->window() != m_window && m_window)
        quick = nullptr;
    m_attached = quick;
    if (!m_root)
        return;
    // A stage's item: the picture sits in it, so what is drawn over the
    // stage (menus, dialogs) is drawn over the video too (decision A-5).
    // Without one (music mode, or the stage went away) it stays in the
    // window's content, as high as the helper's window would be.
    QQuickItem *parent = m_attached && m_mode != QLatin1StringView("music") ? m_attached.data()
                                                                            : (m_window ? m_window->contentItem() : nullptr);
    if (parent && m_root->parentItem() != parent) {
        m_root->setParentItem(parent);
        m_root->setZ(parent == (m_window ? m_window->contentItem() : nullptr) ? 1e6 : 0);
    }
    disconnect(m_attachedGone);
    if (m_attached)
        m_attachedGone = connect(m_attached, &QObject::destroyed, this, [this] {
            // ~QQuickItem has already let go of the picture: back to the window.
            if (m_root && m_window)
                m_root->setParentItem(m_window->contentItem());
            place();
        });
    place();
}

void WebPlayerChannel::place()
{
    if (!m_root)
        return;
    QQuickItem *parent = m_root->parentItem();
    if (!parent)
        return;
    // Bounds are in window (scene) coordinates, as for the helper's window.
    const QPointF local = parent->mapFromScene(m_bounds.topLeft());
    m_root->setPosition(local);
    m_root->setSize(QSizeF(std::max(1.0, m_bounds.width()), std::max(1.0, m_bounds.height())));
    m_root->setProperty("radius", m_radius);
    m_root->setVisible(m_visible);
}

void WebPlayerChannel::write(const QByteArray &line)
{
    if (m_closing)
        return;
    if (!m_running) {
        // Before the page exists: kept, as a process keeps its stdin.
        if (m_buffer.size() + line.size() <= 64 * maxLine)
            m_buffer += line;
        return;
    }
    for (const QByteArray &part : line.split('\n'))
        if (!part.isEmpty() && part.size() <= maxLine)
            handle(QJsonDocument::fromJson(part).object());
}

void WebPlayerChannel::emitLine(const QJsonObject &event)
{
    emit output(QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n');
}

void WebPlayerChannel::handle(const QJsonObject &command)
{
    const QString op = command.value(QLatin1StringView("op")).toString();
    const bool service = m_mode == QLatin1StringView("service");
    if (op == QLatin1StringView("load")) {
        if (m_pageReady)
            load(command);
        else
            m_pendingLoad = command;
    } else if (op == QLatin1StringView("play")) {
        run(QStringLiteral("katsodi.play()"));
    } else if (op == QLatin1StringView("pause")) {
        run(QStringLiteral("katsodi.pause()"));
    } else if (op == QLatin1StringView("seek")) {
        const double position = command.value(QLatin1StringView("position")).toDouble(-1);
        if (position >= 0 && position <= 172800)
            run(QStringLiteral("katsodi.seek(%1)").arg(position, 0, 'f', 3));
    } else if (op == QLatin1StringView("volume")) {
        const int value = command.value(QLatin1StringView("value")).toInt(-1);
        if (value >= 0 && value <= 100)
            run(QStringLiteral("katsodi.volume(%1)").arg(value));
    } else if (op == QLatin1StringView("rate")) {
        const double rate = command.value(QLatin1StringView("value")).toDouble(1);
        if (rate >= 0.85 && rate <= 1.15)
            run(QStringLiteral("katsodi.rate && katsodi.rate(%1)").arg(rate, 0, 'f', 3));
    } else if (op == QLatin1StringView("unload")) {
        run(QStringLiteral("katsodi.unload()"));
    } else if (op == QLatin1StringView("geometry")) {
        const int x = command.value(QLatin1StringView("x")).toInt(), y = command.value(QLatin1StringView("y")).toInt();
        const int w = command.value(QLatin1StringView("w")).toInt(), h = command.value(QLatin1StringView("h")).toInt();
        if (w < 0 || h < 0 || w > 16384 || h > 16384 || qAbs(x) > 16384 || qAbs(y) > 16384)
            return;
        const int radius = command.value(QLatin1StringView("radius")).toInt();
        m_radius = radius > 0 && radius <= 64 ? radius : 0;
        m_bounds = QRectF(x, y, std::max(1, w), std::max(1, h));
        place();
    } else if (op == QLatin1StringView("visible")) {
        m_visible = command.value(QLatin1StringView("value")).toBool();
        place();
    } else if (service && op == QLatin1StringView("back")) {
        if (m_root)
            QMetaObject::invokeMethod(m_root, "goBack");
    } else if (service && op == QLatin1StringView("forward")) {
        if (m_root)
            QMetaObject::invokeMethod(m_root, "goForward");
    }
}

void WebPlayerChannel::load(const QJsonObject &command)
{
    const QString kind = command.value(QLatin1StringView("kind")).toString();
    const QString source = command.value(QLatin1StringView("source")).toString();
    if (m_mode == QLatin1StringView("service")) {
        const QUrl url(source, QUrl::StrictMode);
        if (kind != QLatin1StringView("service") || source.size() > 2048 || url.scheme() != QLatin1StringView("https")
            || !browsable(url) || !m_root)
            return;
        m_serviceGeneration = qint64(command.value(QLatin1StringView("generation")).toDouble());
        QVariant current;
        QMetaObject::invokeMethod(m_root, "currentUrl", Q_RETURN_ARG(QVariant, current));
        // Already there (the host chose what they were watching): no reload.
        if (QUrl(current.toString()).adjusted(QUrl::RemoveFragment) != url.adjusted(QUrl::RemoveFragment))
            navigate(url);
        return;
    }
    static const QStringList kinds{QStringLiteral("youtube"), QStringLiteral("vimeo"), QStringLiteral("soundcloud"),
                                    QStringLiteral("spotify"), QStringLiteral("embed"),
                                    QStringLiteral("vk"), QStringLiteral("twitch"), QStringLiteral("frame"),
                                    QStringLiteral("page"), QStringLiteral("stream"), QStringLiteral("tiktok")};
    if (!kinds.contains(kind) || source.size() > 2048)
        return;
    run(QStringLiteral("katsodi.load(%1, %2, %3, %4)")
            .arg(qint64(command.value(QLatin1StringView("generation")).toDouble()))
            .arg(jsString(kind), jsString(source),
                 command.value(QLatin1StringView("controls")).toBool() ? QStringLiteral("true") : QStringLiteral("false")));
}

void WebPlayerChannel::navigate(const QUrl &url)
{
    if (m_root)
        QMetaObject::invokeMethod(m_root, "navigate", Q_ARG(QVariant, url.toString()));
}

void WebPlayerChannel::run(const QString &script, std::function<void(const QVariant &)> done)
{
    if (!m_root || m_closing)
        return;
    const int id = m_nextScript++;
    if (done) {
        if (m_callbacks.size() > 64)
            m_callbacks.clear(); // a page that never answers cannot grow this
        m_callbacks.insert(id, std::move(done));
    }
    QMetaObject::invokeMethod(m_root, "run", Q_ARG(QVariant, id), Q_ARG(QVariant, script));
}

void WebPlayerChannel::scriptResult(int id, const QVariant &result)
{
    const auto done = m_callbacks.take(id);
    if (done && !m_closing)
        done(result);
}

void WebPlayerChannel::poll()
{
    if (!m_pageReady || !m_root)
        return;
    run(QStringLiteral("window.katsodi ? katsodi.poll() : ''"), [this](const QVariant &value) {
        const QString text = value.toString();
        if (text.isEmpty() || text.size() > 8192)
            return;
        const QJsonObject state = QJsonDocument::fromJson(text.toUtf8()).object();
        if (state.isEmpty())
            return;
        const bool events = !state.value(QLatin1StringView("events")).toArray().isEmpty();
        if (!events && text == m_lastState && !state.value(QLatin1StringView("playing")).toBool())
            return;
        m_lastState = text;
        QJsonObject out = state;
        out.insert(QStringLiteral("ev"), QStringLiteral("state"));
        if (m_mode == QLatin1StringView("service"))
            out.insert(QStringLiteral("generation"), double(m_serviceGeneration));
        // A frame player's cover: one real click in the player's middle
        // (CSS pixels of this page; the page asks at most twice per source).
        const QJsonObject pressAt = state.value(QLatin1StringView("press")).toObject();
        out.remove(QStringLiteral("press"));
        if (m_mode != QLatin1StringView("service") && !pressAt.isEmpty()) {
            const double x = pressAt.value(QLatin1StringView("x")).toDouble(-1);
            const double y = pressAt.value(QLatin1StringView("y")).toDouble(-1);
            if (x >= 0 && y >= 0 && x <= 8192 && y <= 8192)
                press(x, y);
        }
        emitLine(out);
    });
}

void WebPlayerChannel::press(double x, double y)
{
    // A real (trusted) click, delivered to the page's own input item only,
    // never to whatever else lies at that point of the window.
    QQuickItem *view = m_root ? m_root->property("view").value<QQuickItem *>() : nullptr;
    if (!view)
        return;
    QQuickItem *target = view;
    for (QQuickItem *child : view->childItems())
        if (child->acceptedMouseButtons() & Qt::LeftButton)
            target = child;
    const QPointF local(x, y);
    const QPointF scene = target->mapToScene(local);
    const QPointF global = m_window ? m_window->mapToGlobal(scene) : scene;
    for (const QEvent::Type type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
        QMouseEvent event(type, local, scene, global, button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &event);
    }
}

bool WebPlayerChannel::isPage(const QUrl &url) const
{
    return url.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment) == m_page;
}

bool WebPlayerChannel::allowNavigation(const QUrl &url, bool mainFrame) const
{
    const QString scheme = url.scheme();
    if (m_mode == QLatin1StringView("service")) {
        if (mainFrame)
            return scheme == QLatin1StringView("https") && browsable(url);
        return (scheme == QLatin1StringView("https") && browsable(url)) || scheme == QLatin1StringView("about")
               || scheme == QLatin1StringView("data") || scheme == QLatin1StringView("blob");
    }
    // Only the provider-only page may be the top document.
    if (mainFrame)
        return isPage(url);
    return scheme == QLatin1StringView("https") || scheme == QLatin1StringView("about");
}

void WebPlayerChannel::newWindow(const QUrl &url, bool userInitiated)
{
    if (!userInitiated || url.scheme() != QLatin1StringView("https") || url.toString().size() > 2048)
        return;
    if (m_mode == QLatin1StringView("service")) {
        // Sign-in and "open in a new window" links stay in this view.
        if (browsable(url))
            navigate(url);
        return;
    }
    // "Watch on YouTube" and similar: the client decides, in the system browser.
    emitLine({{QStringLiteral("ev"), QStringLiteral("external")}, {QStringLiteral("url"), url.toString()}});
}

void WebPlayerChannel::fullScreen(bool on)
{
    emitLine({{QStringLiteral("ev"), QStringLiteral("fullscreen")}, {QStringLiteral("value"), on}});
}

void WebPlayerChannel::loadFinished(bool ok, bool stopped, int errorCode)
{
    if (m_mode == QLatin1StringView("service")) {
        m_pageReady = true;
        emitLine({{QStringLiteral("ev"), QStringLiteral("page")}});
        return;
    }
    if (!ok) {
        // A navigation the guard refused (a provider's frame trying to take
        // the top document) ends here too, while the player page stays
        // loaded and playing: not a failure (ERR_ABORTED is -3).
        if ((stopped || errorCode == -3) && m_pageReady) {
            emitLine({{QStringLiteral("ev"), QStringLiteral("diag")}, {QStringLiteral("what"), QStringLiteral("navigation")},
                      {QStringLiteral("status"), errorCode}});
            return;
        }
        m_pageReady = false;
        emitLine({{QStringLiteral("ev"), QStringLiteral("error")}, {QStringLiteral("code"), QStringLiteral("page")}});
        return;
    }
    m_pageReady = true;
    emitLine({{QStringLiteral("ev"), QStringLiteral("page")}});
    if (!m_pendingLoad.isEmpty())
        load(std::exchange(m_pendingLoad, {}));
}

void WebPlayerChannel::rendererGone(int status)
{
    // The page's own renderer ended (crash, kill or out of memory): as the
    // helper reports a failed render process.
    Q_UNUSED(status)
    m_pageReady = false;
    emitLine({{QStringLiteral("ev"), QStringLiteral("error")}, {QStringLiteral("code"), QStringLiteral("renderer")}});
}

void WebPlayerChannel::tearDown()
{
    m_poll.stop();
    m_callbacks.clear();
    if (m_root) {
        m_root->setVisible(false);
        m_root->setParentItem(nullptr);
        delete m_root;
        m_root = nullptr;
    }
    if (m_profile) {
        m_profile->setUrlRequestInterceptor(nullptr);
        delete m_profile;
        m_profile = nullptr;
    }
    m_interceptor.reset();
    m_running = false;
}

void WebPlayerChannel::closeInput()
{
    if (m_closing)
        return;
    m_closing = true;
    tearDown();
    // Chromium lets go of the folder shortly after the profile is gone.
    const QString folder = m_keepProfile ? QString() : m_profileFolder;
    QTimer::singleShot(300, this, [this, folder] {
        if (!folder.isEmpty())
            QDir(folder).removeRecursively();
        emit finished();
    });
}

void WebPlayerChannel::stopNow()
{
    disconnect(this, nullptr, nullptr, nullptr);
    m_closing = true;
    tearDown();
    if (m_keepProfile || m_profileFolder.isEmpty())
        return;
    for (int attempt = 0; attempt < 10 && QDir(m_profileFolder).exists(); ++attempt) {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
        if (QDir(m_profileFolder).removeRecursively())
            break;
        QThread::msleep(50);
    }
}

} // namespace katsodi
