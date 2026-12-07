#include "platform/Platform.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QSysInfo>

namespace katsodi {
namespace {

constexpr auto appId = "watch.katsodi.Katsodi";

QString desktopEntryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + u'/'
           + QLatin1StringView(appId) + QStringLiteral(".desktop");
}

QString iconPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/icons/hicolor/scalable/apps/") + QLatin1StringView(appId) + QStringLiteral(".svg");
}

/**
 * The environment for a desktop tool we start (xdg-mime): the AppImage's
 * own library and Qt paths removed, so the system's tools never load our
 * copies of Qt (LINUX_APP_SPEC section 11, item 4).
 */
QProcessEnvironment cleanEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"LD_LIBRARY_PATH", "LD_PRELOAD", "QT_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH",
                             "QT_QPA_PLATFORM_PLUGIN_PATH", "QTWEBENGINEPROCESS_PATH", "QTWEBENGINE_RESOURCES_PATH",
                             "QTWEBENGINE_LOCALES_PATH", "APPDIR", "APPIMAGE", "ARGV0", "OWD", "PYTHONHOME"})
        environment.remove(QString::fromLatin1(name));
    return environment;
}

bool runTool(const QString &program, const QStringList &arguments)
{
    if (QStandardPaths::findExecutable(program).isEmpty())
        return false;
    QProcess process;
    process.setProcessEnvironment(cleanEnvironment());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    return process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

} // namespace

Platform::Platform(QObject *parent) : QObject(parent)
{
#ifdef Q_OS_WIN
    m_shareSound = true; // process loopback (ProcessAudio)
#else
    // Demo sound needs the PipeWire capture (LINUX_APP_SPEC 9.11), not built
    // yet; the shared browser needs the katsodi-browser process next to us.
    m_shareSound = false;
    m_browserHost = QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/katsodi-browser"));
#endif
}

bool Platform::playerIsSceneItem() const
{
#ifdef Q_OS_WIN
    return false;
#else
    return true;
#endif
}

bool Platform::windowPreviews() const
{
    // Wayland has no way to list or picture other applications' windows:
    // the system's own picker (xdg-desktop-portal) chooses instead.
    return sessionType() != QLatin1StringView("wayland");
}

bool Platform::shareSoundSources() const
{
#ifdef Q_OS_WIN
    return false; // the sound follows the shared window's application
#else
    return true;
#endif
}

bool Platform::canPositionWindows() const
{
    return sessionType() != QLatin1StringView("wayland");
}

bool Platform::selfUpdate() const
{
    const QString format = packageFormat();
    return format == QLatin1StringView("installer") || format == QLatin1StringView("appimage");
}

QString Platform::sessionType() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("windows");
#else
    const QString platform = QGuiApplication::platformName();
    if (platform.startsWith(QLatin1StringView("wayland")))
        return QStringLiteral("wayland");
    if (platform == QLatin1StringView("xcb"))
        return QStringLiteral("x11");
    return platform; // offscreen (captures, tests) and the like
#endif
}

QString Platform::packageFormat() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("installer");
#else
    if (!qEnvironmentVariableIsEmpty("FLATPAK_ID") || QFileInfo::exists(QStringLiteral("/.flatpak-info")))
        return QStringLiteral("flatpak");
    if (!qEnvironmentVariableIsEmpty("APPIMAGE"))
        return QStringLiteral("appimage");
    return QStringLiteral("build");
#endif
}

bool Platform::canRegisterLinks() const
{
    // The Flatpak exports its own entry; Windows' installer registers links.
    const QString format = packageFormat();
    return format == QLatin1StringView("appimage") || format == QLatin1StringView("build");
}

bool Platform::linksRegistered() const
{
#ifdef Q_OS_WIN
    return true;
#else
    QFile entry(desktopEntryPath());
    return entry.open(QIODevice::ReadOnly) && entry.read(16384).contains("X-Katsodi-Registered=true");
#endif
}

bool Platform::registerLinks()
{
#ifdef Q_OS_WIN
    return false;
#else
    if (!canRegisterLinks())
        return false;
    // The AppImage file itself is what the menu starts (it may move: then
    // registering again updates the entry).
    const QString program = !qEnvironmentVariableIsEmpty("APPIMAGE") ? qEnvironmentVariable("APPIMAGE")
                                                                     : QCoreApplication::applicationFilePath();
    if (program.contains(u'"') || program.contains(u'\n'))
        return false;
    QDir().mkpath(QFileInfo(desktopEntryPath()).absolutePath());
    QDir().mkpath(QFileInfo(iconPath()).absolutePath());
    QFile::remove(iconPath());
    QFile::copy(QStringLiteral(":/katsodi/icons/logo.svg"), iconPath());
    QFile::setPermissions(iconPath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup
                                          | QFileDevice::ReadOther);
    QFile entry(desktopEntryPath());
    if (!entry.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QString quoted = program;
    quoted.replace(u'\\', QStringLiteral("\\\\")).replace(u'`', QStringLiteral("\\`")).replace(u'$', QStringLiteral("\\$"));
    entry.write(QStringLiteral("[Desktop Entry]\n"
                               "Type=Application\n"
                               "Name=Katsodi\n"
                               "GenericName=Watch together\n"
                               "GenericName[ru]=Смотреть вместе\n"
                               "Comment=Watch and listen together in rooms\n"
                               "Comment[ru]=Смотрите и слушайте вместе в комнатах\n"
                               "Exec=\"%1\" %u\n"
                               "Icon=%2\n"
                               "Terminal=false\n"
                               "Categories=AudioVideo;Video;Network;Chat;\n"
                               "MimeType=x-scheme-handler/katsodi;\n"
                               "StartupNotify=true\n"
                               "StartupWMClass=%2\n"
                               "SingleMainWindow=true\n"
                               "X-Katsodi-Registered=true\n")
                    .arg(quoted, QLatin1StringView(appId))
                    .toUtf8());
    entry.close();
    runTool(QStringLiteral("update-desktop-database"),
            {QFileInfo(desktopEntryPath()).absolutePath()});
    const bool ok = runTool(QStringLiteral("xdg-mime"),
                            {QStringLiteral("default"), QLatin1StringView(appId) + QStringLiteral(".desktop"),
                             QStringLiteral("x-scheme-handler/katsodi")});
    emit changed();
    return ok;
#endif
}

bool Platform::unregisterLinks()
{
#ifdef Q_OS_WIN
    return false;
#else
    if (!linksRegistered())
        return true;
    const bool removed = QFile::remove(desktopEntryPath());
    QFile::remove(iconPath());
    runTool(QStringLiteral("update-desktop-database"), {QFileInfo(desktopEntryPath()).absolutePath()});
    emit changed();
    return removed;
#endif
}

void Platform::setShareSoundAvailable(bool on)
{
    if (on != m_shareSound) {
        m_shareSound = on;
        emit changed();
    }
}

void Platform::setBrowserHostAvailable(bool on)
{
    if (on != m_browserHost) {
        m_browserHost = on;
        emit changed();
    }
}

QString Platform::widevinePath()
{
#ifdef Q_OS_LINUX
    // Where Google Chrome installs the module (Qt WebEngine looks there too),
    // and the per-user place some distributions use.
    const QString arch = QSysInfo::currentCpuArchitecture() == QLatin1StringView("arm64") ? QStringLiteral("linux_arm64")
                                                                                          : QStringLiteral("linux_x64");
    const QStringList candidates{
        QStringLiteral("/opt/google/chrome/WidevineCdm/_platform_specific/%1/libwidevinecdm.so").arg(arch),
        QDir::homePath() + QStringLiteral("/.local/lib/libwidevinecdm.so"),
        QStringLiteral("/usr/lib/chromium/WidevineCdm/_platform_specific/%1/libwidevinecdm.so").arg(arch),
    };
    for (const QString &candidate : candidates)
        if (QFileInfo(candidate).isReadable())
            return candidate;
#endif
    return {};
}

QVariantMap Platform::linuxServices()
{
    QFile file(QStringLiteral(":/katsodi/platform/services-linux.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().value(QLatin1StringView("services")).toObject().toVariantMap();
}

QString Platform::serviceState(const QString &service) const
{
#ifdef Q_OS_WIN
    Q_UNUSED(service)
    return QStringLiteral("ok");
#else
    const QString verdict = linuxServices().value(service).toString();
    if (verdict == QLatin1StringView("no"))
        return QStringLiteral("unavailable");
    return widevinePath().isEmpty() ? QStringLiteral("needsChrome") : QStringLiteral("ok");
#endif
}

void Platform::copyDetails(const QString &version) const
{
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(details(version));
}

QString Platform::details(const QString &version) const
{
    return QStringLiteral("Katsodi %1 · %2 · %3 · %4 · %5")
        .arg(version, QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(), sessionType(), packageFormat());
}

} // namespace katsodi
