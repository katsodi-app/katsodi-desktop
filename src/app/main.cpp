// Katsodi desktop client: application-owned Qt Quick interface. It renders
// no website pages; shared data comes from /api/native/v1 on the server.
#include "domain/Text.h"
#include "BuildConfig.h"
#include "application/Session.h"
#include "infrastructure/api/ApiClient.h"
#include "infrastructure/credentials/CredentialStore.h"
#include "presentation/ChatModel.h"
#include "presentation/FandomModel.h"
#include "presentation/Preferences.h"
#include "presentation/RoomController.h"
#include "presentation/RoomListModel.h"
#include "presentation/Strings.h"
#include "presentation/EmojiText.h"
#include "presentation/ThemeController.h"
#include "presentation/VoiceController.h"
#include "presentation/PlayerController.h"
#include "presentation/BrowserController.h"
#include "presentation/PeopleController.h"
#include "presentation/MusicController.h"
#include "presentation/MusicPlayerController.h"
#include "presentation/DiscordPresence.h"
#include "presentation/Updater.h"
#include "presentation/ScreenController.h"
#include "app/PosterImageProvider.h"
#include "app/ChatImageProvider.h"
#include "domain/DeepLink.h"
#include "presentation/SearchModel.h"
#include "infrastructure/storage/LocalLibrary.h"
#include "platform/Platform.h"
#include "platform/SystemInfo.h"
#ifdef KATSODI_LINUX
#  include "platform/linux/WebPlayerChannel.h"
#  include <QtWebEngineQuick/qtwebenginequickglobal.h>
#  include <rhi/qrhi.h>
#  include <unistd.h>
#endif
#ifdef KATSODI_WITH_LIVEKIT
#include "media/livekit/LiveKitVoiceEngine.h"
#include "media/livekit/LiveKitScreenEngine.h"
#endif

#include <QDesktopServices>
#include <QColor>
#include <QDir>
#include <QSettings>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <QFileInfo>
#include <QFont>
#include <QQmlContext>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QtQml/qqmlextensionplugin.h>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <memory>
#include <QUrl>

using namespace katsodi;

namespace {

/** Production: fixed origin. Development: a bare loopback origin only. */
QUrl apiOrigin()
{
    if (!build::development)
        return QUrl(QString::fromLatin1(build::productionOrigin));
    const QString value = qEnvironmentVariable("KATSODI_API_ORIGIN");
    const QUrl url(value.isEmpty() ? QStringLiteral("http://127.0.0.1:8787") : value);
    const bool loopback = url.host() == QLatin1StringView("127.0.0.1") || url.host() == QLatin1StringView("localhost");
    if (url.isValid() && (url.scheme() == QLatin1StringView("http") || url.scheme() == QLatin1StringView("https"))
        && loopback && url.userInfo().isEmpty() && (url.path().isEmpty() || url.path() == QLatin1StringView("/"))
        && !url.hasQuery())
        return url.adjusted(QUrl::RemovePath);
    qWarning("KATSODI_API_ORIGIN must be a loopback origin; using http://127.0.0.1:8787");
    return QUrl(QStringLiteral("http://127.0.0.1:8787"));
}

/** Opens only http(s) addresses in the system browser. */
class Links : public QObject {
    Q_OBJECT
    /** The Katsodi Discord invitation. */
    Q_PROPERTY(QString discord READ discord CONSTANT)
public:
    QString discord() const { return QStringLiteral("https://discord.gg/hDpZq49wCU"); }
    using QObject::QObject;
    Q_INVOKABLE bool openExternal(const QString &address) const
    {
        const QUrl url(address, QUrl::StrictMode);
        if (!url.isValid() || address.size() > 2048 || !url.userInfo().isEmpty()
            || (url.scheme() != QLatin1StringView("https") && url.scheme() != QLatin1StringView("http")))
            return false;
        return QDesktopServices::openUrl(url);
    }
    Q_INVOKABLE QString host(const QString &address) const { return QUrl(address).host(); }
    /**
     * Removes the sign-ins of the service and music players (the helper's
     * kept profile). False while a player still uses it (a room or music is
     * open): those files are locked.
     */
    Q_INVOKABLE bool forgetServiceSignIns() const
    {
#ifdef KATSODI_LINUX
        QDir folder(WebPlayerChannel::accountsFolder());
#else
        const QString base = qEnvironmentVariable("LOCALAPPDATA");
        if (base.isEmpty())
            return false;
        QDir folder(QDir(base).filePath(QStringLiteral("Katsodi/accounts")));
#endif
        return !folder.exists() || folder.removeRecursively();
    }
    /**
     * A cover's colour for a backdrop (as music apps tint their pages): the
     * most saturated tones of the picture, averaged, darkened to sit under
     * light text. Transparent for no picture.
     */
    Q_INVOKABLE QColor coverTone(const QVariant &picture) const
    {
        const QImage image = picture.value<QImage>().scaled(24, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                 .convertToFormat(QImage::Format_RGB32);
        if (image.isNull())
            return QColor(Qt::transparent);
        double r = 0, g = 0, b = 0, weight = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor c(image.pixel(x, y));
                // Vivid, not too dark or too light pixels count most.
                const double w = 0.05 + c.hsvSaturationF() * c.hsvSaturationF() * (1.0 - std::abs(c.valueF() - 0.6));
                r += c.redF() * w; g += c.greenF() * w; b += c.blueF() * w; weight += w;
            }
        QColor tone = QColor::fromRgbF(float(r / weight), float(g / weight), float(b / weight));
        float h, s, v;
        tone.getHsvF(&h, &s, &v);
        return QColor::fromHsvF(h < 0 ? 0 : h, std::min(1.0f, s * 1.25f + 0.1f), std::clamp(v, 0.32f, 0.5f));
    }
    /** "netflix", "hbomax", "primevideo", "disneyplus", "crunchyroll" or "". */
    Q_INVOKABLE QString service(const QString &address) const { return katsodi::streamingService(address); }

    /** Grows when a video title arrives (cards re-read videoTitle). */
    Q_PROPERTY(int titles READ titles NOTIFY titlesChanged)
    int titles() const { return int(m_titles.size()); }
    /**
     * A YouTube video's title for a room card, from YouTube's public oEmbed
     * (the same page the thumbnail comes from; no key, nothing of ours sent).
     * Empty until known; each video is asked once per run.
     */
    Q_INVOKABLE QString videoTitle(const QString &address)
    {
        static const QRegularExpression youtube(QStringLiteral(
            R"(^https://(?:www\.|m\.)?(?:youtube\.com/(?:watch\?(?:.*&)?v=|shorts/|live/)|youtu\.be/)([A-Za-z0-9_-]{11}))"));
        const QString id = youtube.match(address).captured(1);
        if (id.isEmpty())
            return {};
        if (m_titles.contains(id) || m_asked.contains(id))
            return m_titles.value(id);
        m_asked.insert(id);
        if (!m_network)
            m_network = new QNetworkAccessManager(this);
        QUrl url(QStringLiteral("https://www.youtube.com/oembed"));
        url.setQuery(QStringLiteral("format=json&url=https://www.youtube.com/watch?v=") + id);
        QNetworkRequest request(url);
        request.setTransferTimeout(10000);
        QNetworkReply *reply = m_network->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError)
                return;
            const QString title = QJsonDocument::fromJson(reply->read(65536)).object()
                                      .value(QLatin1StringView("title")).toString().simplified().left(200);
            if (title.isEmpty())
                return;
            m_titles.insert(id, title);
            emit titlesChanged();
        });
        return {};
    }
signals:
    void titlesChanged();

private:
    QNetworkAccessManager *m_network = nullptr;
    QHash<QString, QString> m_titles;
    QSet<QString> m_asked;
};

void restoreGeometry(QQuickWindow *window, const Preferences &preferences)
{
    const QRect saved = preferences.windowGeometry();
    bool visible = false;
    for (const QScreen *screen : QGuiApplication::screens())
        if (saved.isValid() && screen->availableGeometry().intersected(saved).width() >= saved.width() / 2
            && screen->availableGeometry().intersected(saved).height() >= saved.height() / 2)
            visible = true;
    if (visible)
        window->setGeometry(saved);
    else if (const QScreen *primary = QGuiApplication::primaryScreen()) {
        const QRect area = primary->availableGeometry();
        const QSize size(std::min(1280, area.width()), std::min(800, area.height()));
        window->setGeometry(QRect(area.center() - QPoint(size.width() / 2, size.height() / 2), size));
    }
    if (preferences.windowMaximized())
        window->showMaximized();
    else
        window->show();
}

/**
 * Fandom artwork: next to the executable (Windows, build trees), or in
 * ../share/katsodi/artwork for an installed Linux build (FHS, AppImage, Flatpak).
 */
QString artworkFolder()
{
    const QString beside = QCoreApplication::applicationDirPath() + QStringLiteral("/artwork");
    if (QFileInfo::exists(beside))
        return beside;
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/katsodi/artwork"));
}

#ifdef KATSODI_LINUX
/**
 * Chromium's switches for the in-process player (LINUX_APP_SPEC 9.7): media
 * may start without a click (the room starts it), fewer renderers in Low
 * mode. A release build ignores the person's own QTWEBENGINE_CHROMIUM_FLAGS
 * and never opens a remote-debugging port.
 */
void prepareWebEngine(const QString &application)
{
    const QSettings stored(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("Katsodi"), application);
    QByteArray flags = "--autoplay-policy=no-user-gesture-required --disable-features=MediaSessionService";
    if (stored.value(QStringLiteral("resourceMode")).toString() == QLatin1StringView("low"))
        flags += " --renderer-process-limit=2";
    const QString widevine = Platform::widevinePath();
    if (!widevine.isEmpty() && !widevine.startsWith(QLatin1StringView("/opt/google/chrome/")))
        flags += " --widevine-path=" + QFile::encodeName(widevine);
    if constexpr (build::development) {
        const QByteArray own = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
        if (!own.isEmpty())
            flags += ' ' + own;
    } else {
        // Release: no debugging port and the Chromium sandbox always on.
        qunsetenv("QTWEBENGINE_REMOTE_DEBUGGING");
        qunsetenv("QTWEBENGINE_DISABLE_SANDBOX");
    }
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
}
#endif

} // namespace

// The app's Qt Quick style (CMake target katsodi_style), linked in statically.
Q_IMPORT_QML_PLUGIN(Katsodi_StylePlugin)

int main(int argc, char *argv[])
{
    // The interface size chosen in Settings (Qt reads it only at start).
    double interfaceScale = 1.0;
    if (qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR") && qEnvironmentVariableIsEmpty("KATSODI_CAPTURE")) {
        const QSettings stored(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("Katsodi"),
                               build::development ? QStringLiteral("Katsodi Dev") : QStringLiteral("Katsodi"));
        bool ok = false;
        const double scale = stored.value(QStringLiteral("interface/scale"), 1.1).toDouble(&ok);
        interfaceScale = ok && scale >= 0.9 && scale <= 1.5 ? scale : 1.1;
        qputenv("QT_SCALE_FACTOR", QByteArray::number(interfaceScale, 'f', 2));
    }
    const QString application = build::development ? QStringLiteral("Katsodi Dev") : QStringLiteral("Katsodi");
#ifdef KATSODI_LINUX
    prepareWebEngine(application);
    // Before the application object: shares the GL context with Chromium.
    QtWebEngineQuick::initialize();
#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Katsodi"));
    QGuiApplication::setApplicationName(application);
    QGuiApplication::setApplicationVersion(QString::fromLatin1(build::version));
#ifdef KATSODI_LINUX
    // Matches watch.katsodi.Katsodi.desktop: icon, Wayland app id, portals.
    QGuiApplication::setDesktopFileName(QStringLiteral("watch.katsodi.Katsodi"));
#endif

    // One instance per user: a second launch asks the first to come forward.
#ifdef KATSODI_LINUX
    // The lock and the socket live in the user's private runtime folder.
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty())
        runtime = QDir::tempPath();
    const QString instance = QStringLiteral("%1/katsodi-%2-%3").arg(runtime, QString::fromLatin1(build::channel))
                                 .arg(::getuid());
    const QString lockPath = instance + QStringLiteral(".lock");
#else
    const QString instance = QStringLiteral("katsodi-%1-%2").arg(QString::fromLatin1(build::channel),
                                                                 qEnvironmentVariable("USERNAME"));
    const QString lockPath = QDir::temp().filePath(instance + QStringLiteral(".lock"));
#endif
    // A katsodi:// link this launch was opened with (from the browser or
    // the shell); only well-formed ones are kept.
    QString link;
    for (const QString &argument : QCoreApplication::arguments().mid(1))
        if (!parseDeepLink(argument).route.isEmpty())
            link = argument.trimmed();
    QLockFile lock(lockPath);
    if (!lock.tryLock(100)) {
        QLocalSocket socket;
        socket.connectToServer(instance);
        if (socket.waitForConnected(1000)) {
            // The running app comes forward and opens the link, if any.
#ifdef KATSODI_LINUX
            // Wayland: the launcher's activation token lets the running window
            // take focus (xdg-activation).
            socket.write(QJsonDocument(QJsonObject{{QStringLiteral("link"), link},
                                                   {QStringLiteral("activation"), qEnvironmentVariable("XDG_ACTIVATION_TOKEN")}})
                             .toJson(QJsonDocument::Compact));
#else
            socket.write(link.isEmpty() ? QByteArray("focus") : "open " + link.toUtf8());
#endif
            socket.waitForBytesWritten(1000);
        }
        return 0;
    }
    QLocalServer::removeServer(instance);
    QLocalServer focusServer;
    focusServer.setSocketOptions(QLocalServer::UserAccessOption);
    focusServer.listen(instance);

    // Katsodi.Style: tooltips and menus in the theme; the rest is Basic.
    QQuickStyle::setStyle(QStringLiteral("Katsodi.Style"));

    Preferences preferences(application);
    preferences.setStartedScale(interfaceScale);
    ThemeController theme(&preferences);
    Strings strings(&preferences);
    EmojiText emoji(artworkFolder() + QStringLiteral("/emoji"));
    ApiClient api(apiOrigin());
    Session session(&api, CredentialStore(application + QStringLiteral("/session")));
    api.setTokenSource(&session);
    const QUrl artwork = QUrl::fromLocalFile(artworkFolder() + QStringLiteral("/fandoms/"));
    FandomModel fandoms(artwork);
    RoomListModel rooms(&api);
    RoomController room(&api, &session, &preferences);
    room.setStrings(&strings);
#ifdef KATSODI_WITH_LIVEKIT
    LiveKitVoiceEngine voiceEngine;
#else
    NullVoiceEngine voiceEngine;
#endif
    VoiceController voice(&api, &room, &voiceEngine);
#ifdef KATSODI_WITH_LIVEKIT
    LiveKitScreenEngine screenEngine;
#else
    NullScreenEngine screenEngine;
#endif
#ifdef KATSODI_WITH_PLAYER
    const QString playerHelper = QCoreApplication::applicationDirPath() + QStringLiteral("/katsodi-player.exe");
#else
    const QString playerHelper;
#endif
#ifdef KATSODI_LINUX
    // Linux: the shared browser is its own process, katsodi-browser, with the
    // same protocol; the players run inside the app (below).
    const QString browserHelper = QCoreApplication::applicationDirPath() + QStringLiteral("/katsodi-browser");
#else
    // The shared browser runs the same helper in browser mode.
    const QString browserHelper = playerHelper;
#endif
    BrowserController browser(apiOrigin(), QFileInfo::exists(browserHelper) ? browserHelper : QString());
    ScreenController screen(&api, &room, &preferences, &screenEngine, &browser);
    SearchModel search(&rooms, &fandoms, &api);
    // The room's Search tab: videos only, apart from the quick search's query.
    SearchModel roomSearch(&rooms, &fandoms, &api);
    roomSearch.setFilter(QStringLiteral("videos"));
    PeopleController people(&api);
    MusicController music(&api, &room);
    LocalLibrary library(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                         + QStringLiteral("/library.sqlite"));
    Links links;
    PlayerController player(&room, &preferences, apiOrigin(),
                            QFileInfo::exists(playerHelper) ? playerHelper : QString());
    // The personal music player: the same helper in music mode, sound only.
    MusicPlayerController musicPlayer(&preferences, apiOrigin(),
                                      QFileInfo::exists(playerHelper) ? playerHelper : QString());
#ifdef KATSODI_LINUX
    // Wayland allows no foreign windows: the provider page is a WebEngineView
    // in our own scene (LINUX_APP_SPEC 9.7, A-5).
    WebPlayerChannel::sweepStaleProfiles();
    player.setChannelFactory([](QObject *parent) -> HelperChannel * { return new WebPlayerChannel(parent); });
    musicPlayer.setChannelFactory([](QObject *parent) -> HelperChannel * { return new WebPlayerChannel(parent); });
#endif
    Platform platform;

    // Discord loads pictures and opens room pages from the public website.
    DiscordPresence discord(&preferences, &room, &musicPlayer, &strings, &fandoms,
                            QUrl(QString::fromLatin1(build::productionOrigin)));

    // Release builds may install updates; development builds only report them.
#ifdef Q_OS_WIN
    Updater updater(&api, QString::fromLatin1(build::version), !build::development);
#else
    // Linux: only a release AppImage with the release key compiled in
    // replaces itself; Flatpak and other packages show the notice only.
    Updater updater(&api, QString::fromLatin1(build::version),
                    !build::development && platform.packageFormat() == QLatin1StringView("appimage")
                        && !Updater::releaseKey().isEmpty());
#endif

    QGuiApplication::setFont(QFont(theme.fontFamily(), 10));

    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Theme", &theme);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "I18n", &strings);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Emoji", &emoji);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Prefs", &preferences);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Account", &session);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Fandoms", &fandoms);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Rooms", &rooms);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Room", &room);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Voice", &voice);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Search", &search);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "RoomSearch", &roomSearch);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Library", &library);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Links", &links);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Player", &player);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Demo", &screen);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Browser", &browser);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "People", &people);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Music", &music);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Tune", &musicPlayer);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Discord", &discord);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Updates", &updater);
    qmlRegisterSingletonInstance("Katsodi.App", 1, 0, "Platform", &platform);
    qmlRegisterUncreatableType<ChatModel>("Katsodi.App", 1, 0, "ChatModel", QStringLiteral("owned by Room"));

    QQmlApplicationEngine engine;
#ifdef KATSODI_LINUX
    WebPlayerChannel::setEngine(&engine);
#endif
    // Chat images: fetched with the account token, kept in memory only.
    engine.addImageProvider(QStringLiteral("chat"), new ChatImageProvider(&api));
    engine.addImageProvider(QStringLiteral("profile"), new ChatImageProvider(&api, ChatImageProvider::Kind::Profile));
    engine.addImageProvider(QStringLiteral("poster"),
                            new PosterImageProvider(artworkFolder()));
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QString::fromLatin1(build::version));
    engine.rootContext()->setContextProperty(QStringLiteral("appChannel"), QString::fromLatin1(build::channel));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Katsodi.Ui", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr
                                                   : qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    restoreGeometry(window, preferences);
#ifdef KATSODI_LINUX
    // No GPU (llvmpipe, software back end): Auto mode counts it as weak.
    QObject::connect(window, &QQuickWindow::sceneGraphInitialized, window, [window] {
        bool software = window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
        if (QRhi *rhi = window->rhi()) {
            const QByteArray device = rhi->driverInfo().deviceName.toLower();
            software = software || device.contains("llvmpipe") || device.contains("softpipe")
                       || rhi->driverInfo().deviceType == QRhiDriverInfo::CpuDevice;
        }
        SystemInfo::instance().setSoftwareRendering(software);
    }, Qt::DirectConnection);
#endif

    const auto openLink = [window](const QString &text) {
        const DeepLink target = parseDeepLink(text);
        if (!target.route.isEmpty())
            QMetaObject::invokeMethod(window, "openLink", Q_ARG(QVariant, target.route), Q_ARG(QVariant, target.id));
    };
    QObject::connect(&focusServer, &QLocalServer::newConnection, window, [&focusServer, window, openLink] {
        while (QLocalSocket *socket = focusServer.nextPendingConnection()) {
            // The message ("focus" or "open <link>") arrives right after connecting.
            QObject::connect(socket, &QLocalSocket::readyRead, window, [socket, window, openLink] {
                const QByteArray message = socket->read(4096);
                if (message.startsWith("open ")) {
                    openLink(QString::fromUtf8(message.mid(5)));
                } else if (message.startsWith('{')) {
                    // Linux: {"link": "...", "activation": "<xdg-activation token>"}.
                    const QJsonObject object = QJsonDocument::fromJson(message).object();
                    const QString token = object.value(QLatin1StringView("activation")).toString();
                    if (!token.isEmpty() && token.size() < 512) {
                        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
                        window->requestActivate();
                    }
                    const QString link = object.value(QLatin1StringView("link")).toString();
                    if (!link.isEmpty())
                        openLink(link);
                }
                socket->deleteLater();
            });
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            if (window->windowStates() & Qt::WindowMinimized)
                window->showNormal();
            window->raise();
            window->requestActivate();
        }
    });
    if (!link.isEmpty())
        QTimer::singleShot(0, window, [openLink, link] { openLink(link); });
    // A quiet check a little after start (nothing is downloaded by itself).
    QTimer::singleShot(8000, &updater, &Updater::check);
    QObject::connect(&app, &QGuiApplication::aboutToQuit, [&] {
        // Quitting ends the room's polling and pings with the process.
        // Quitting ends the call first: microphone and speakers are released.
        voice.leave();
        player.shutdown();
        musicPlayer.shutdown();
        screen.shutdown();
        room.close();
        const bool maximized = window->windowStates() & Qt::WindowMaximized;
        if (!maximized)
            preferences.saveWindow(window->geometry(), false);
        else
            preferences.saveWindow(preferences.windowGeometry(), true);
    });

    session.start();
    rooms.reload();

    // Development builds only: KATSODI_CAPTURE=<folder> saves a screenshot of
    // each route in KATSODI_CAPTURE_ROUTES (comma-separated) and quits. Used
    // for visual checks of the native screens; never compiled into releases.
    if constexpr (build::development) {
        const QString folder = qEnvironmentVariable("KATSODI_CAPTURE");
        if (!folder.isEmpty()) {
            const QStringList routes = qEnvironmentVariable("KATSODI_CAPTURE_ROUTES",
                                                            QStringLiteral("home,rooms,fandoms,settings,signin"))
                                           .split(u',', Qt::SkipEmptyParts);
            // Optional: palette, language and window size for this run only.
            const QString originalTheme = preferences.theme(), originalLocale = preferences.locale(),
                          originalMode = preferences.resourceMode();
            if (qEnvironmentVariableIsSet("KATSODI_CAPTURE_THEME"))
                preferences.setTheme(qEnvironmentVariable("KATSODI_CAPTURE_THEME"));
            if (qEnvironmentVariableIsSet("KATSODI_CAPTURE_LOCALE"))
                preferences.setLocale(qEnvironmentVariable("KATSODI_CAPTURE_LOCALE"));
            // KATSODI_CAPTURE_STILL=1: no animations, for a window that is not
            // presented (a locked session never advances them).
            if (qEnvironmentVariableIsSet("KATSODI_CAPTURE_STILL"))
                preferences.setResourceMode(QStringLiteral("low"));
            const QStringList size = qEnvironmentVariable("KATSODI_CAPTURE_SIZE").split(u'x');
            if (size.size() == 2)
                window->resize(size[0].toInt(), size[1].toInt());
            QObject::connect(&app, &QCoreApplication::aboutToQuit, [&preferences, originalTheme, originalLocale, originalMode] {
                preferences.setResourceMode(originalMode);
                preferences.setTheme(originalTheme);
                preferences.setLocale(originalLocale);
            });
            auto *timer = new QTimer(&app);
            auto step = std::make_shared<int>(-1);
            QObject::connect(timer, &QTimer::timeout, &app, [=] {
                if (*step >= 0 && *step < routes.size()) {
                    const QString name = routes[*step].section(u':', 0, 0);
                    window->grabWindow().save(QDir(folder).filePath(name.section(u'=', 0, 0) + QStringLiteral(".png")));
                }
                ++*step;
                if (*step >= routes.size()) {
                    QCoreApplication::quit();
                    return;
                }
                // "name" or "name:id", optional "=theme/locale" suffix handled by the caller.
                const QString spec = routes[*step];
                const QString route = spec.section(u':', 0, 0);
                const QString id = spec.section(u':', 1, 1);
                QMetaObject::invokeMethod(window, "captureStep", Q_ARG(QVariant, route), Q_ARG(QVariant, id));
            });
            // KATSODI_CAPTURE_WAIT=<ms>: longer per screen (network pictures).
            const int wait = qEnvironmentVariableIntValue("KATSODI_CAPTURE_WAIT");
            timer->start(wait >= 1000 && wait <= 60000 ? wait : 3500);
        }
    }
    return QGuiApplication::exec();
}

#include "main.moc"
