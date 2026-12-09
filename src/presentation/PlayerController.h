#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include "presentation/HelperChannel.h"
#include <QTimer>
#include <QUrl>
#include <QWindow>

namespace katsodi {

class RoomController;
class Preferences;

/**
 * The room's official provider player (YouTube, Vimeo, SoundCloud), shown
 * by the separate katsodi-player helper as a child window over the stage.
 *
 * - The helper starts only while an open room has a synchronizable source
 *   and a visible stage has asked for it; it stops 20 s after the room no
 *   longer needs it, and with the client.
 * - Commands and events travel over the helper's own stdin/stdout pipes.
 * - Shared timeline as on the website and Android: everyone follows the
 *   server's play/pause/position, seeking only past 3 s of drift (with a
 *   growing wait while seeks do not help); a host's own play/pause and a
 *   seek away from the room are published, never the echo of applied state.
 *   A host's finished link plays the next queued one.
 */
class PlayerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    /** "off", "starting", "loading", "ready" or "error". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY changed)
    /** The helper's own code for the last failure ("sdk", "page", "renderer"…), for support. */
    Q_PROPERTY(QString errorCode READ errorCode NOTIFY changed)
    /** Still loading after 10 s: the stage offers to load again and to contact support. */
    Q_PROPERTY(bool loadingSlow READ loadingSlow NOTIFY changed)
    /** The website's contact page, for support. */
    Q_PROPERTY(QString supportUrl READ supportUrl CONSTANT)
    Q_PROPERTY(bool playing READ playing NOTIFY progress)
    Q_PROPERTY(double position READ position NOTIFY progress)
    Q_PROPERTY(double duration READ duration NOTIFY progress)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /** Host: the track plays again when it ends (instead of the next one). */
    Q_PROPERTY(bool repeat READ repeat WRITE setRepeat NOTIFY repeatChanged)
    /** True while a popup covers the stage: the helper window hides. */
    Q_PROPERTY(bool obscured READ obscured WRITE setObscured NOTIFY changed)
    /** A subscription service page (Netflix and the like): where it is now. */
    Q_PROPERTY(QString pageUrl READ pageUrl NOTIFY progress)
    Q_PROPERTY(QString pageTitle READ pageTitle NOTIFY progress)
public:
    PlayerController(RoomController *room, Preferences *preferences, QUrl origin, QString helperPath,
                     QObject *parent = nullptr);
    ~PlayerController() override;

    bool available() const { return !m_helperPath.isEmpty() || bool(m_factory); }
    /**
     * Linux: the player runs inside the app (Qt WebEngine) instead of the
     * helper process. Set before the interface reads `available`.
     */
    void setChannelFactory(HelperFactory factory) { m_factory = std::move(factory); }
    /**
     * The stage's picture item (PlayerStage, MiniPlayer): where an in-app
     * player draws, so a popup over the stage draws over the video too.
     */
    Q_INVOKABLE void attachItem(QObject *item);
    QString state() const { return m_state; }
    QString errorKey() const { return m_errorKey; }
    QString errorCode() const { return m_errorCode; }
    bool loadingSlow() const { return m_loadingSlow; }
    QString supportUrl() const;
    bool playing() const { return m_playing; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    int volume() const { return m_volume; }
    void setVolume(int value);
    bool obscured() const { return m_obscured; }
    void setObscured(bool value);

    /**
     * Where the stage wants the player, in the window's logical pixels.
     * Called by the stage on every frame it moves; unchanged values are free.
     */
    Q_INVOKABLE void setSurface(QWindow *window, qreal x, qreal y, qreal width, qreal height, bool visible);
    /**
     * A music room: only the sound is used. The helper runs in its music mode
     * (keeps playing off screen) as a small window outside the visible part
     * of the app window; the room draws its own player.
     */
    Q_INVOKABLE void setAudioSurface(QWindow *window);
    /** Host: publishes play/pause. Others: local play/pause only while the room has no timeline. */
    Q_INVOKABLE void togglePlay();
    /** Host only: publishes a new position. */
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void retry();
    /** Loads the current source again from the start (a load that hangs). */
    Q_INVOKABLE void reload();
    bool repeat() const { return m_repeat; }
    void setRepeat(bool on) { if (on != m_repeat) { m_repeat = on; emit repeatChanged(); } }
    QString pageUrl() const { return m_pageUrl; }
    QString pageTitle() const { return m_pageTitle; }
    /** A service page: one step back in its own history. */
    Q_INVOKABLE void back();
    /** Stops the helper now (client exit). */
    void shutdown();

    /** Where the shared timeline is now, from the last snapshot (public for tests). */
    static double expectedPosition(const QString &state, double position, qint64 elapsedMs);

signals:
    void repeatChanged();
    /** The provider's own full-screen button (the room shows its full screen). */
    void fullscreenRequested(bool on);
    void changed();
    void progress();
    void volumeChanged();
    /** The provider asked to open a page (e.g. "Watch on YouTube"); https only. */
    void externalRequested(const QString &url);

private:
    void roomChanged();
    void ensureHelper();
    void stopHelper();
    void send(const QJsonObject &command);
    void readEvents(const QByteArray &bytes);
    void handle(const QJsonObject &event);
    void applyServer();
    void publish(const QString &state, double position);
    void publishStarted();
    void setState(const QString &state, const QString &errorKey = {}, const QString &errorCode = {});
    void pushGeometry();
    bool suppressed() const { return m_suppress.isValid() && m_suppress.elapsed() < 2500; }
    /** Follows the room's timeline: a seek (with the learned lead) or a gentle speed change. */
    void follow(bool roomPlaying, double expected, bool changedPlaying, bool jumped);
    void setRate(double rate);
    /** Asks the player to play or pause (remembered, so the person's own change tells apart). */
    void command(bool play);

    RoomController *m_room;
    Preferences *m_preferences;
    QUrl m_origin;
    QString m_helperPath;
    HelperFactory m_factory;
    HelperChannel *m_helper = nullptr;
    QPointer<QObject> m_item;
    QByteArray m_buffer;
    QTimer m_idle;
    QTimer m_slowLoad; // a load that takes long shows what the provider shows
    bool m_loadingLong = false;
    QPointer<QWindow> m_window;
    QRect m_surface;
    bool m_surfaceVisible = false, m_obscured = false, m_sentVisible = false;
    QRect m_sentGeometry;
    QString m_state = QStringLiteral("off"), m_errorKey, m_errorCode;
    QString m_loadedSource;
    qint64 m_generation = 0, m_appliedStamp = -1;
    bool m_ready = false, m_playing = false, m_wantedByStage = false;
    double m_position = 0, m_duration = 0, m_lastPosition = 0, m_serverPosition = -1;
    int m_volume = 80;
    // How far a seek lands behind (the player buffers after it): learned, added to the next one.
    double m_lead = 0;
    bool m_measureLead = false;
    double m_rate = 1;
    // Catch-up seeks in a row that left the player out of reach (each doubles the wait).
    int m_misses = 0;
    // The play or pause this device last asked for (-1: none), and whether the player has been seen in it since.
    int m_commanded = -1;
    bool m_reached = false;
    QElapsedTimer m_receivedAt, m_suppress, m_sinceLastPosition, m_sinceDriftFix, m_sinceRevert, m_sinceCommand;
    // Still loading after 10 s: the stage offers a reload and support.
    QTimer m_verySlow;
    bool m_loadingSlow = false;
    QString m_pendingState;
    double m_pendingPosition = -1;
    bool m_audio = false; // the helper runs in music mode, off screen
    bool m_repeat = false;
    bool m_publishStart = false; // the host's new track plays here; tell the room once the server has it
    QString m_helperMode; // "", "music" or "service": the running helper's mode
    QString wantedMode() const;
    bool m_servicePage = false; // service mode: a page is loaded (shown even without a video)
    QString m_pageUrl, m_pageTitle;
};

} // namespace katsodi
