#include "presentation/Preferences.h"
#include <cmath>
#include <algorithm>
#include <QCoreApplication>
#include <QProcess>

#include <QLocale>
#include <QThread>

#include "platform/SystemInfo.h"

namespace katsodi {

namespace {
/** The interface languages: strings.json carries a table for each. */
bool isLocale(const QString &locale)
{
    return locale == QLatin1StringView("ru") || locale == QLatin1StringView("en") || locale == QLatin1StringView("pl");
}
} // namespace

Preferences::Preferences(const QString &application, QObject *parent)
    : QObject(parent), m_settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("Katsodi"), application)
{
    const QString theme = m_settings.value(QStringLiteral("theme")).toString();
    m_theme = isTheme(theme) ? theme : QStringLiteral("obsidian");
    const QString locale = m_settings.value(QStringLiteral("locale")).toString();
    const QLocale::Language system = QLocale::system().language();
    m_locale = isLocale(locale)             ? locale
               : system == QLocale::Russian ? QStringLiteral("ru")
               : system == QLocale::Polish  ? QStringLiteral("pl")
                                            : QStringLiteral("en");
    const QString mode = m_settings.value(QStringLiteral("resourceMode")).toString();
    m_resourceMode = mode == QLatin1StringView("standard") || mode == QLatin1StringView("low")
                         ? mode
                         : QStringLiteral("auto");
    m_backdrop = m_settings.value(QStringLiteral("backdrop")).toString() == QLatin1StringView("theme")
                     ? QStringLiteral("theme")
                     : QStringLiteral("adaptive");
    connect(&SystemInfo::instance(), &SystemInfo::changed, this, &Preferences::resourceModeChanged);
}

bool Preferences::isTheme(const QString &value)
{
    static const QStringList themes{QStringLiteral("obsidian"), QStringLiteral("ember"),
                                    QStringLiteral("aurora"),   QStringLiteral("violet"),
                                    QStringLiteral("paper"),    QStringLiteral("system")};
    return themes.contains(value);
}

bool Preferences::autoLow(quint64 memoryBytes, int threads)
{
    constexpr quint64 twoGiB = 2ull * 1024 * 1024 * 1024;
    return (memoryBytes > 0 && memoryBytes <= twoGiB) || (threads > 0 && threads <= 2);
}

bool Preferences::lowResources() const
{
    if (m_resourceMode == QLatin1StringView("low"))
        return true;
    if (m_resourceMode == QLatin1StringView("standard"))
        return false;
    const SystemInfo &system = SystemInfo::instance();
    return autoLow(system.physicalMemory(), QThread::idealThreadCount()) || system.powerSaver()
           || system.softwareRendering();
}

bool Preferences::reduceMotion() const { return lowResources() || SystemInfo::instance().animationsOff(); }

bool Preferences::discordActivity() const { return m_settings.value(QStringLiteral("discordActivity"), true).toBool(); }
bool Preferences::skipBrowserNotice() const { return m_settings.value(QStringLiteral("skipBrowserNotice"), false).toBool(); }
int Preferences::browserQuality() const
{
    return m_settings.value(QStringLiteral("browserQuality")).toInt() == 1080 ? 1080 : 720;
}
int Preferences::browserFramesPerSecond() const
{
    const int stored = m_settings.value(QStringLiteral("browserFps")).toInt();
    return stored == 15 || stored == 30 ? stored : (lowResources() ? 15 : 30);
}

void Preferences::setDiscordActivity(bool on)
{
    if (on != discordActivity()) {
        m_settings.setValue(QStringLiteral("discordActivity"), on);
        emit sharingChanged();
    }
}
void Preferences::setSkipBrowserNotice(bool on)
{
    if (on != skipBrowserNotice()) {
        m_settings.setValue(QStringLiteral("skipBrowserNotice"), on);
        emit sharingChanged();
    }
}
void Preferences::setBrowserQuality(int lines)
{
    lines = lines >= 1080 ? 1080 : 720;
    if (lines != browserQuality()) {
        m_settings.setValue(QStringLiteral("browserQuality"), lines);
        emit sharingChanged();
    }
}
void Preferences::setBrowserFramesPerSecond(int fps)
{
    fps = fps >= 30 ? 30 : 15;
    if (fps != browserFramesPerSecond()) {
        m_settings.setValue(QStringLiteral("browserFps"), fps);
        emit sharingChanged();
    }
}

void Preferences::setTheme(const QString &theme)
{
    if (!isTheme(theme) || theme == m_theme)
        return;
    m_theme = theme;
    m_settings.setValue(QStringLiteral("theme"), theme);
    emit themeChanged();
}

void Preferences::setLocale(const QString &locale)
{
    if (!isLocale(locale) || locale == m_locale)
        return;
    m_locale = locale;
    m_settings.setValue(QStringLiteral("locale"), locale);
    emit localeChanged();
}

void Preferences::setBackdrop(const QString &backdrop)
{
    if ((backdrop != QLatin1StringView("adaptive") && backdrop != QLatin1StringView("theme")) || backdrop == m_backdrop)
        return;
    m_backdrop = backdrop;
    m_settings.setValue(QStringLiteral("backdrop"), backdrop);
    emit backdropChanged();
}

void Preferences::setResourceMode(const QString &mode)
{
    if ((mode != QLatin1StringView("auto") && mode != QLatin1StringView("standard")
         && mode != QLatin1StringView("low"))
        || mode == m_resourceMode)
        return;
    m_resourceMode = mode;
    m_settings.setValue(QStringLiteral("resourceMode"), mode);
    emit resourceModeChanged();
}

QRect Preferences::windowGeometry() const
{
    const QRect rect = m_settings.value(QStringLiteral("window/geometry")).toRect();
    return rect.width() >= 320 && rect.height() >= 420 && rect.width() <= 16384 && rect.height() <= 16384
               ? rect
               : QRect();
}

bool Preferences::windowMaximized() const
{
    return m_settings.value(QStringLiteral("window/maximized")).toBool();
}

void Preferences::saveWindow(const QRect &normal, bool maximized)
{
    m_settings.setValue(QStringLiteral("window/geometry"), normal);
    m_settings.setValue(QStringLiteral("window/maximized"), maximized);
}

} // namespace katsodi


namespace katsodi {

double Preferences::uiScale() const
{
    bool ok = false;
    const double scale = m_settings.value(QStringLiteral("interface/scale"), 1.1).toDouble(&ok);
    return ok && scale >= 0.9 && scale <= 1.5 ? scale : 1.1;
}

void Preferences::setUiScale(double scale)
{
    scale = std::round(std::clamp(scale, 0.9, 1.5) * 20.0) / 20.0;
    if (qFuzzyCompare(scale, uiScale()))
        return;
    m_settings.setValue(QStringLiteral("interface/scale"), scale);
    emit scaleChanged();
}

void Preferences::restart()
{
    m_settings.sync();
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    QCoreApplication::quit();
}

QVariantMap Preferences::roomPlaylist(const QString &roomId) const
{
    if (roomId.size() != 36)
        return {};
    return m_settings.value(QStringLiteral("roomPlaylists/%1").arg(roomId)).toMap();
}

void Preferences::setRoomPlaylist(const QString &roomId, const QVariantMap &playlist)
{
    if (roomId.size() != 36)
        return;
    m_settings.setValue(QStringLiteral("roomPlaylists/%1").arg(roomId), playlist);
}

QVariantMap Preferences::ownTrack(const QString &roomId) const
{
    if (roomId.size() != 36)
        return {};
    return m_settings.value(QStringLiteral("ownTracks/%1").arg(roomId)).toMap();
}

void Preferences::setOwnTrack(const QString &roomId, const QVariantMap &track)
{
    if (roomId.size() != 36)
        return;
    if (track.isEmpty())
        m_settings.remove(QStringLiteral("ownTracks/%1").arg(roomId));
    else
        m_settings.setValue(QStringLiteral("ownTracks/%1").arg(roomId), track);
}

bool Preferences::hideBotMessages() const
{
    return m_settings.value(QStringLiteral("room/hideBots"), false).toBool();
}

void Preferences::setHideBotMessages(bool hide)
{
    if (hide == hideBotMessages())
        return;
    m_settings.setValue(QStringLiteral("room/hideBots"), hide);
    emit roomViewChanged();
}

int Preferences::chatWidth() const
{
    const int stored = m_settings.value(QStringLiteral("room/chatWidth"), 0).toInt();
    return stored >= minChatWidth && stored <= maxChatWidth ? stored : 0;
}

void Preferences::setChatWidth(int width)
{
    const int value = width <= 0 ? 0 : qBound(minChatWidth, width, maxChatWidth);
    if (value == chatWidth())
        return;
    m_settings.setValue(QStringLiteral("room/chatWidth"), value);
    emit roomViewChanged();
}

} // namespace katsodi
