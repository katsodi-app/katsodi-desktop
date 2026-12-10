#pragma once
#include <QObject>
#include <QRect>
#include <QSettings>
#include <QVariantMap>

namespace katsodi {

/**
 * Small local preferences (theme, language, resource mode, window
 * geometry), validated on read. Nothing about the account is stored here.
 */
class Preferences : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(QString resourceMode READ resourceMode WRITE setResourceMode NOTIFY resourceModeChanged)
    /** The window background: "adaptive" (from the art on screen, the default) or "theme" (the palette's colours). */
    Q_PROPERTY(QString backdrop READ backdrop WRITE setBackdrop NOTIFY backdropChanged)
    Q_PROPERTY(bool lowResources READ lowResources NOTIFY resourceModeChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY resourceModeChanged)
    // Discord activity (what is watched or listened to) while Discord runs.
    Q_PROPERTY(bool discordActivity READ discordActivity WRITE setDiscordActivity NOTIFY sharingChanged)
    // The warning before a shared browser opens can be turned off.
    Q_PROPERTY(bool skipBrowserNotice READ skipBrowserNotice WRITE setSkipBrowserNotice NOTIFY sharingChanged)
    // Shared browser picture: 720 or 1080 lines, 15 or 30 frames a second.
    Q_PROPERTY(int browserQuality READ browserQuality WRITE setBrowserQuality NOTIFY sharingChanged)
    Q_PROPERTY(int browserFramesPerSecond READ browserFramesPerSecond WRITE setBrowserFramesPerSecond NOTIFY sharingChanged)
    /** Interface size: 0.9 to 1.5 (1 = Windows' own), applied at the next start. */
    Q_PROPERTY(double uiScale READ uiScale WRITE setUiScale NOTIFY scaleChanged)
    /** Rooms: bots' messages left out of the chat on this device. */
    Q_PROPERTY(bool hideBotMessages READ hideBotMessages WRITE setHideBotMessages NOTIFY roomViewChanged)
    /** Rooms: the chat column's width in pixels (0 = automatic). */
    Q_PROPERTY(int chatWidth READ chatWidth WRITE setChatWidth NOTIFY roomViewChanged)
public:
    explicit Preferences(const QString &application, QObject *parent = nullptr);

    QString theme() const { return m_theme; }
    QString locale() const { return m_locale; }
    QString resourceMode() const { return m_resourceMode; }
    QString backdrop() const { return m_backdrop; }
    bool lowResources() const;
    /** Low resources, or the system asked for fewer animations. */
    bool reduceMotion() const;

    void setTheme(const QString &theme);
    void setLocale(const QString &locale);
    void setResourceMode(const QString &mode);
    void setBackdrop(const QString &backdrop);

    bool discordActivity() const;
    bool skipBrowserNotice() const;
    int browserQuality() const;
    int browserFramesPerSecond() const;
    void setDiscordActivity(bool on);
    void setSkipBrowserNotice(bool on);
    void setBrowserQuality(int lines);
    void setBrowserFramesPerSecond(int fps);

    bool hideBotMessages() const;
    void setHideBotMessages(bool hide);
    int chatWidth() const;
    void setChatWidth(int width);
    static constexpr int minChatWidth = 280, maxChatWidth = 640;

    double uiScale() const;
    void setUiScale(double scale);
    /** The interface size the app started with (for "restart to apply"). */
    Q_INVOKABLE double startedScale() const { return m_startedScale; }
    void setStartedScale(double scale) { m_startedScale = scale; }
    /** Restarts the app (the new interface size needs a fresh start). */
    Q_INVOKABLE void restart();
    /** A music room's loaded playlist on this device: { title, cover, owner } or empty. */
    QVariantMap roomPlaylist(const QString &roomId) const;
    void setRoomPlaylist(const QString &roomId, const QVariantMap &playlist);
    /** "Everyone their own" music rooms: { item, url } this device plays in a room (never sent anywhere). */
    QVariantMap ownTrack(const QString &roomId) const;
    /** An empty map forgets it. */
    void setOwnTrack(const QString &roomId, const QVariantMap &track);

    QRect windowGeometry() const;
    bool windowMaximized() const;
    void saveWindow(const QRect &normal, bool maximized);

    static bool isTheme(const QString &value);
    /** Auto picks Low only on a clear hint: ≤ 2 GiB RAM or ≤ 2 threads. */
    static bool autoLow(quint64 memoryBytes, int threads);

signals:
    void themeChanged();
    void localeChanged();
    void resourceModeChanged();
    void backdropChanged();
    void sharingChanged();
    void scaleChanged();
    void roomViewChanged();

private:
    QSettings m_settings;
    QString m_theme, m_locale, m_resourceMode, m_backdrop;
    double m_startedScale = 1.0;
};

} // namespace katsodi
