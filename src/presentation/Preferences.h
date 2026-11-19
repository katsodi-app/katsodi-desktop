#pragma once
#include <QObject>
#include <QRect>
#include <QSettings>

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
    Q_PROPERTY(bool lowResources READ lowResources NOTIFY resourceModeChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY resourceModeChanged)
    // Discord activity (what is watched or listened to) while Discord runs.
    Q_PROPERTY(bool discordActivity READ discordActivity WRITE setDiscordActivity NOTIFY sharingChanged)
    // The warning before a shared browser opens can be turned off.
    Q_PROPERTY(bool skipBrowserNotice READ skipBrowserNotice WRITE setSkipBrowserNotice NOTIFY sharingChanged)
    // Shared browser picture: 720 or 1080 lines, 15 or 30 frames a second.
    Q_PROPERTY(int browserQuality READ browserQuality WRITE setBrowserQuality NOTIFY sharingChanged)
    Q_PROPERTY(int browserFramesPerSecond READ browserFramesPerSecond WRITE setBrowserFramesPerSecond NOTIFY sharingChanged)
public:
    explicit Preferences(const QString &application, QObject *parent = nullptr);

    QString theme() const { return m_theme; }
    QString locale() const { return m_locale; }
    QString resourceMode() const { return m_resourceMode; }
    bool lowResources() const;
    /** Low resources, or the system asked for fewer animations. */
    bool reduceMotion() const;

    void setTheme(const QString &theme);
    void setLocale(const QString &locale);
    void setResourceMode(const QString &mode);

    bool discordActivity() const;
    bool skipBrowserNotice() const;
    int browserQuality() const;
    int browserFramesPerSecond() const;
    void setDiscordActivity(bool on);
    void setSkipBrowserNotice(bool on);
    void setBrowserQuality(int lines);
    void setBrowserFramesPerSecond(int fps);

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
    void sharingChanged();

private:
    QSettings m_settings;
    QString m_theme, m_locale, m_resourceMode;
};

} // namespace katsodi
