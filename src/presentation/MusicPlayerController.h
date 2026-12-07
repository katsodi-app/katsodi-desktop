#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include "presentation/HelperChannel.h"
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWindow>

namespace katsodi {

class Preferences;

/**
 * The app's own music player: a personal queue (not a room), played by the
 * katsodi-player helper in music mode, kept off screen so only the sound is
 * used. YouTube and SoundCloud play in full; Spotify plays through its
 * official embed, which without a Spotify login is the track preview and
 * has no volume control. Apple Music and TikTok links have no player.
 */
class MusicPlayerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    /** "off", "loading", "ready" or "error". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY changed)
    /** { title, artists, cover, url, kind, duration } or empty. */
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)
    Q_PROPERTY(QVariantList queue READ queue NOTIFY changed)
    Q_PROPERTY(int index READ index NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY progress)
    Q_PROPERTY(double position READ position NOTIFY progress)
    Q_PROPERTY(double duration READ duration NOTIFY progress)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY changed)
    /** "off", "all" or "one". */
    Q_PROPERTY(QString repeat READ repeat NOTIFY changed)
    /** The current provider takes seek and volume commands. */
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY changed)
    Q_PROPERTY(bool canVolume READ canVolume NOTIFY changed)
public:
    MusicPlayerController(Preferences *preferences, QUrl origin, QString helperPath, QObject *parent = nullptr);
    ~MusicPlayerController() override;

    bool available() const { return !m_helperPath.isEmpty() || bool(m_factory); }
    /** Linux: the player runs inside the app (see PlayerController::setChannelFactory). */
    void setChannelFactory(HelperFactory factory) { m_factory = std::move(factory); }
    QString state() const { return m_state; }
    QString errorKey() const { return m_errorKey; }
    QVariantMap current() const;
    QVariantList queue() const { return m_queue; }
    int index() const { return m_index; }
    bool playing() const { return m_playing; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    int volume() const { return m_volume; }
    void setVolume(int value);
    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool value);
    QString repeat() const { return m_repeat; }
    bool canSeek() const;
    bool canVolume() const;

    /** The provider a track link plays with: youtube, soundcloud, spotify, or empty. */
    static QString playableKind(const QString &url);
    Q_INVOKABLE QString kindOf(const QString &url) const { return playableKind(url); }

    /** The window the helper attaches to (the app window). */
    Q_INVOKABLE void attach(QWindow *window);
    /** Replaces the queue with these tracks and plays the one at start. */
    Q_INVOKABLE void playList(const QVariantList &tracks, int start, bool shuffled = false);
    Q_INVOKABLE void playAt(int index);
    /** Adds a track after the current one (or plays it when nothing plays). */
    Q_INVOKABLE void playNext(const QVariantMap &track);
    /** Appends playable tracks to the end of the queue (starts it when empty). */
    Q_INVOKABLE void enqueue(const QVariantList &tracks);
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void cycleRepeat();
    Q_INVOKABLE void stop();
    void shutdown();

    /** The order after shuffling, the chosen track first (public for tests). */
    static QList<int> shuffledOrder(int count, int first, quint32 seed);
    /** Which queue position follows (public for tests); -1 ends playback. */
    static int following(int index, int count, const QString &repeat, bool forward);

signals:
    void changed();
    void progress();
    void volumeChanged();

private:
    void load();
    void ensureHelper();
    void send(const QJsonObject &command);
    void readEvents(const QByteArray &bytes);
    void handle(const QJsonObject &event);
    void setState(const QString &state, const QString &errorKey = {});
    void finished();

    Preferences *m_preferences;
    QUrl m_origin;
    QString m_helperPath;
    QPointer<QWindow> m_window;
    HelperFactory m_factory;
    HelperChannel *m_helper = nullptr;
    QByteArray m_buffer;
    QVariantList m_queue;
    int m_index = -1;
    qint64 m_generation = 0;
    QString m_state = QStringLiteral("off"), m_errorKey, m_repeat = QStringLiteral("off");
    bool m_ready = false, m_playing = false, m_shuffle = false, m_wantPlay = false;
    double m_position = 0, m_duration = 0;
    int m_volume = 70;
    QTimer m_idle;
};

} // namespace katsodi
