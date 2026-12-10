#include "presentation/PlayerController.h"

#include "presentation/Preferences.h"
#include "presentation/RoomController.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace katsodi {
namespace {

// The room's sync (the same rules on the website and in Android's
// TimelineSync): a gap of a few seconds is fine, since every seek makes the
// player buffer, and chasing a small gap made players stutter in place.
// Further than seekSeconds from the shared time while it plays, a seek, at
// most every fixGapMs, the wait doubling (up to maxFixGapMs) after each seek
// that did not bring the player within reach; between nudgeSeconds and that,
// a speed of up to 10 % more or less where the player has one.
constexpr double seekSeconds = 3.0;
// While the room is paused everyone stops on nearly the same frame.
constexpr double pausedSeekSeconds = 1.0;
constexpr double nudgeSeconds = 1.0;
constexpr double settledSeconds = 0.3;
constexpr qint64 fixGapMs = 8000;
constexpr qint64 maxFixGapMs = 60000;
// A member's own play or pause is undone at most this often.
constexpr qint64 revertGapMs = 1000;
// A player seen in the asked state this long after the ask has reached it.
constexpr qint64 settleMs = 800;
// Still loading after this: the stage offers to load again and support.
constexpr int verySlowMs = 10000;
constexpr qsizetype maxEventLine = 16 * 1024;

} // namespace

PlayerController::PlayerController(RoomController *room, Preferences *preferences, QUrl origin, QString helperPath,
                                   QObject *parent)
    : QObject(parent), m_room(room), m_preferences(preferences), m_origin(std::move(origin)),
      m_helperPath(std::move(helperPath))
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(20000);
    connect(&m_idle, &QTimer::timeout, this, &PlayerController::stopHelper);
    // A player still loading after a few seconds may be waiting for the person
    // (a consent page, a robot check): the window shows what it shows.
    m_slowLoad.setSingleShot(true);
    m_slowLoad.setInterval(6000);
    connect(&m_slowLoad, &QTimer::timeout, this, [this]() {
        m_loadingLong = m_state == QLatin1StringView("loading");
        pushGeometry();
    });
    m_verySlow.setSingleShot(true);
    m_verySlow.setInterval(verySlowMs);
    connect(&m_verySlow, &QTimer::timeout, this, [this]() {
        const bool slow = m_state == QLatin1StringView("loading") || m_state == QLatin1StringView("starting");
        if (slow != m_loadingSlow) {
            m_loadingSlow = slow;
            emit changed();
        }
    });
    connect(m_room, &RoomController::stateChanged, this, &PlayerController::roomChanged);
    connect(m_room, &RoomController::roomChanged, this, &PlayerController::roomChanged);
    // A host's change made while the previous one was in flight goes next.
    connect(m_room, &RoomController::sendChanged, this, [this]() {
        if (!m_room->steering() && !m_pendingState.isEmpty()) {
            const QString state = std::exchange(m_pendingState, {});
            publish(state, std::exchange(m_pendingPosition, -1));
        }
    });
}

PlayerController::~PlayerController() { shutdown(); }

double PlayerController::expectedPosition(const QString &state, double position, qint64 elapsedMs)
{
    if (!std::isfinite(position) || position < 0)
        return 0;
    return state == QLatin1StringView("playing") ? position + std::max<qint64>(0, elapsedMs) / 1000.0 : position;
}

void PlayerController::setState(const QString &state, const QString &errorKey, const QString &errorCode)
{
    if (m_state == state && m_errorKey == errorKey && m_errorCode == errorCode)
        return;
    const bool wasLoading = m_state == QLatin1StringView("loading") || m_state == QLatin1StringView("starting");
    m_state = state;
    m_errorKey = errorKey;
    m_loadingLong = false;
    if (state == QLatin1StringView("loading"))
        m_slowLoad.start();
    else
        m_slowLoad.stop();
    // Starting, then loading: one 10 s wait from the first of them.
    const bool loading = state == QLatin1StringView("loading") || state == QLatin1StringView("starting");
    if (!loading) {
        m_verySlow.stop();
        m_loadingSlow = false;
    } else if (!wasLoading) {
        m_loadingSlow = false;
        m_verySlow.start();
    }
    m_errorCode = errorCode;
    emit changed();
}

void PlayerController::setVolume(int value)
{
    value = std::clamp(value, 0, 100);
    if (value == m_volume)
        return;
    m_volume = value;
    emit volumeChanged();
    if (m_ready)
        send({{QStringLiteral("op"), QStringLiteral("volume")}, {QStringLiteral("value"), m_volume}});
}

void PlayerController::setObscured(bool value)
{
    if (value == m_obscured)
        return;
    m_obscured = value;
    emit changed();
    pushGeometry();
}

void PlayerController::setSurface(QWindow *window, qreal x, qreal y, qreal width, qreal height, bool visible)
{
    const QRect rect(qRound(x), qRound(y), qRound(width), qRound(height));
    const bool windowChanged = window != m_window;
    if (m_audio) {
        // Only a picture that is actually shown leaves the sound-only mode
        // (a stage being destroyed reports an empty, hidden surface).
        if (!visible || rect.width() <= 0 || rect.height() <= 0)
            return;
        // From a music room to a picture: the helper restarts in its usual mode.
        m_audio = false;
        stopHelper();
    }
    if (!windowChanged && rect == m_surface && visible == m_surfaceVisible)
        return;
    if (windowChanged && m_helper)
        stopHelper(); // the helper is a child of one window; start again for another
    m_window = window;
    m_surface = rect;
    m_surfaceVisible = visible && rect.width() > 0 && rect.height() > 0;
    if (m_surfaceVisible)
        m_wantedByStage = true;
    roomChanged();
    pushGeometry();
}

void PlayerController::attachItem(QObject *item)
{
    // The latest stage to show the picture holds it (the mini player and a
    // room's stage hand it over as either appears).
    if (m_item == item)
        return;
    m_item = item;
    if (m_helper && !m_audio)
        m_helper->attachItem(item);
}

void PlayerController::setAudioSurface(QWindow *window)
{
    if (!window)
        return;
    if (!m_audio || window != m_window) {
        if (m_helper)
            stopHelper(); // restarts in music mode once it has quit
        m_audio = true;
        m_window = window;
        m_sentGeometry = {};
        m_sentVisible = false;
    }
    m_wantedByStage = true;
    roomChanged();
}

QString PlayerController::wantedMode() const
{
    if (m_audio)
        return QStringLiteral("music");
    return m_room->syncKind() == QLatin1StringView("service") ? QStringLiteral("service") : QString();
}

void PlayerController::back()
{
    if (m_helperMode == QLatin1StringView("service"))
        send({{QStringLiteral("op"), QStringLiteral("back")}});
}

void PlayerController::pushGeometry()
{
    if (!m_helper || !m_helper->active())
        return;
    if (m_audio) {
        // Sound only: a small window outside the visible part of the app window.
        if (m_sentVisible)
            return;
        m_sentVisible = true;
        send({{QStringLiteral("op"), QStringLiteral("geometry")}, {QStringLiteral("x"), -400}, {QStringLiteral("y"), -400},
              {QStringLiteral("w"), 320}, {QStringLiteral("h"), 180}});
        send({{QStringLiteral("op"), QStringLiteral("visible")}, {QStringLiteral("value"), true}});
        return;
    }
    // A service page shows as soon as it has loaded (sign-in, browsing), not
    // only once it has a video. So does VK's player while it loads: it may
    // first ask "are you a robot?" and wait for a click on Continue, which
    // nobody could give a hidden window (the load then ran out at 20 s).
    const bool vkLoading = m_state == QLatin1StringView("loading") && m_room->syncKind() == QLatin1StringView("vk");
    const bool show = m_surfaceVisible && !m_obscured && (m_ready || m_servicePage || vkLoading || m_loadingLong);
    if (show && m_surface != m_sentGeometry) {
        m_sentGeometry = m_surface;
        send({{QStringLiteral("op"), QStringLiteral("geometry")},
              {QStringLiteral("x"), m_surface.x()}, {QStringLiteral("y"), m_surface.y()},
              {QStringLiteral("w"), m_surface.width()}, {QStringLiteral("h"), m_surface.height()},
              {QStringLiteral("radius"), 13}, // the stage frame's radius (14) less its border
              {QStringLiteral("dpr"), m_window ? m_window->devicePixelRatio() : 0.0}});
    }
    if (show != m_sentVisible) {
        m_sentVisible = show;
        send({{QStringLiteral("op"), QStringLiteral("visible")}, {QStringLiteral("value"), show}});
    }
}

void PlayerController::roomChanged()
{
    const bool open = !m_room->roomId().isEmpty() && !m_room->closed();
    const bool synced = !m_room->syncKind().isEmpty();
    // VK, Twitch, TikTok, the players without an API ("frame") and direct
    // HLS streams: the embed or stream the server resolves, driven like YouTube.
    const QString kind = m_room->syncKind();
    const bool embedded = kind == QLatin1StringView("vk") || kind == QLatin1StringView("twitch") || kind == QLatin1StringView("frame")
                          || kind == QLatin1StringView("stream") || kind == QLatin1StringView("tiktok");
    const QString source = !open ? QString() : embedded ? m_room->embedUrl() : synced ? m_room->source() : m_room->embedUrl();
    if (source.isEmpty()) {
        m_wantedByStage = m_wantedByStage && open;
        if (!m_loadedSource.isEmpty()) {
            m_loadedSource.clear();
            m_ready = false;
            m_playing = false;
            m_position = m_duration = 0;
            send({{QStringLiteral("op"), QStringLiteral("unload")}});
            emit progress();
        }
        if (m_helper && !m_idle.isActive())
            m_idle.start();
        if (!m_helper)
            setState(QStringLiteral("off"));
        return;
    }
    m_idle.stop();
    if (!available() || !m_wantedByStage || !m_window)
        return;
    // A helper of another mode (picture, sound only, service) quits first;
    // the finished handler comes back here.
    if (m_helper && m_helperMode != wantedMode()) {
        if (!m_helper->property("stopping").toBool())
            stopHelper();
        return;
    }
    ensureHelper();
    if (source != m_loadedSource) {
        m_loadedSource = source;
        m_publishStart = false;
        m_ready = false;
        m_playing = false;
        m_position = m_duration = 0;
        m_appliedStamp = -1;
        m_rate = 1; // a new player starts at normal speed
        m_measureLead = false;
        m_misses = 0;
        m_commanded = -1;
        m_reached = false;
        ++m_generation;
        setState(QStringLiteral("loading"));
        emit progress();
        pushGeometry();
        send({{QStringLiteral("op"), QStringLiteral("load")},
              {QStringLiteral("generation"), double(m_generation)},
              {QStringLiteral("kind"), synced ? m_room->syncKind() : m_room->embedKind()},
              {QStringLiteral("source"), source},
              {QStringLiteral("controls"), m_room->playerControl()}});
    }
    // Every snapshot re-extrapolates the position to its server time, so the
    // local clock restarts with each new value, not only with a new change.
    if (m_room->playbackPosition() != m_serverPosition || !m_receivedAt.isValid()) {
        m_serverPosition = m_room->playbackPosition();
        m_receivedAt.start();
    }
    publishStarted();
    // An embed has no shared timeline.
    if (synced && !m_publishStart && m_room->playbackStamp() != m_appliedStamp)
        applyServer();
}

void PlayerController::ensureHelper()
{
    if (m_helper)
        return;
    m_helper = m_factory ? m_factory(this) : new ProcessChannel(m_helperPath, this);
    QStringList arguments{QStringLiteral("--origin"), m_origin.toString(QUrl::RemovePath | QUrl::StripTrailingSlash),
                          QStringLiteral("--parent"), QString::number(quintptr(m_window->winId()))};
    m_helperMode = wantedMode();
    if (!m_helperMode.isEmpty())
        arguments << QStringLiteral("--mode") << m_helperMode;
    if (!m_audio)
        m_helper->attachItem(m_item);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // Fewer renderer processes in Low mode.
    if (m_preferences->lowResources())
        environment.insert(QStringLiteral("KATSODI_PLAYER_LOW"), QStringLiteral("1"));
    connect(m_helper, &HelperChannel::output, this, &PlayerController::readEvents);
    connect(m_helper, &HelperChannel::finished, this, [this] {
        const bool expected = m_helper && m_helper->property("stopping").toBool();
        m_helper->deleteLater();
        m_helper = nullptr;
        m_ready = false;
        m_playing = false;
        m_loadedSource.clear();
        m_sentGeometry = {};
        m_sentVisible = false;
        emit progress();
        m_servicePage = false;
        m_pageUrl.clear();
        m_pageTitle.clear();
        if (expected) {
            setState(QStringLiteral("off"));
            // Stopped to change mode (picture / sound only): start again if still wanted.
            QTimer::singleShot(0, this, &PlayerController::roomChanged);
        }
        else
            setState(QStringLiteral("error"), QStringLiteral("playerCrashed"));
    });
    connect(m_helper, &HelperChannel::failedToStart, this, [this] {
        m_helper->deleteLater();
        m_helper = nullptr;
        m_loadedSource.clear();
        setState(QStringLiteral("error"), QStringLiteral("playerUnavailable"));
    });
    setState(QStringLiteral("starting"));
    m_helper->start(arguments, environment);
}

void PlayerController::stopHelper()
{
    m_idle.stop();
    if (!m_helper)
        return;
    m_helper->setProperty("stopping", true);
    // Closing stdin is the helper's signal to quit; kill only if it hangs.
    m_helper->closeInput();
    QPointer<HelperChannel> helper = m_helper;
    QTimer::singleShot(3000, this, [helper]() {
        if (helper && helper->running())
            helper->kill();
    });
}

void PlayerController::shutdown()
{
    if (!m_helper)
        return;
    // Synchronous stop: the finished handler (which clears m_helper) must
    // not run in the middle of it.
    HelperChannel *helper = std::exchange(m_helper, nullptr);
    disconnect(helper, nullptr, this, nullptr);
    helper->stopNow();
    delete helper;
}

void PlayerController::retry()
{
    if (m_state != QLatin1StringView("error"))
        return;
    setState(QStringLiteral("off"));
    m_loadedSource.clear();
    roomChanged();
}

void PlayerController::reload()
{
    // A helper that never came up starts anew (its finished handler loads again).
    if (m_state == QLatin1StringView("starting") && m_helper) {
        stopHelper();
        return;
    }
    setState(QStringLiteral("off"));
    m_loadedSource.clear();
    roomChanged();
}

QString PlayerController::supportUrl() const
{
    return m_origin.resolved(QUrl(QStringLiteral("/contact"))).toString();
}

void PlayerController::command(bool play)
{
    m_commanded = play ? 1 : 0;
    m_reached = false;
    m_sinceCommand.start();
}

void PlayerController::send(const QJsonObject &command)
{
    if (!m_helper || !m_helper->running())
        return;
    m_helper->write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
}

void PlayerController::readEvents(const QByteArray &bytes)
{
    m_buffer += bytes;
    qsizetype end;
    while ((end = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(end);
        m_buffer.remove(0, end + 1);
        if (line.size() <= maxEventLine)
            handle(QJsonDocument::fromJson(line).object());
    }
    if (m_buffer.size() > maxEventLine)
        m_buffer.clear();
}

void PlayerController::handle(const QJsonObject &event)
{
    const QString kind = event.value(QLatin1StringView("ev")).toString();
    if (kind == QLatin1StringView("external")) {
        const QUrl url(event.value(QLatin1StringView("url")).toString());
        if (url.isValid() && url.scheme() == QLatin1StringView("https") && url.userInfo().isEmpty())
            emit externalRequested(url.toString());
        return;
    }
    if (kind == QLatin1StringView("fullscreen")) {
        emit fullscreenRequested(event.value(QLatin1StringView("value")).toBool());
        return;
    }
    if (kind == QLatin1StringView("error")) {
        setState(QStringLiteral("error"), QStringLiteral("playerFailed"),
                 event.value(QLatin1StringView("code")).toString().left(24));
        return;
    }
    if (kind == QLatin1StringView("page") && m_helperMode == QLatin1StringView("service")) {
        m_servicePage = true;
        if (m_state == QLatin1StringView("loading"))
            setState(QStringLiteral("ready"));
        pushGeometry();
        return;
    }
    if (kind != QLatin1StringView("state"))
        return;
    // Answers about an earlier source are dropped.
    if (qint64(event.value(QLatin1StringView("generation")).toDouble()) != m_generation)
        return;
    const QString error = event.value(QLatin1StringView("error")).toString();
    if (!error.isEmpty()) {
        m_ready = false;
        setState(QStringLiteral("error"), error == QLatin1StringView("embed_blocked") ? QStringLiteral("playerBlocked")
                                                                                      : QStringLiteral("playerFailed"),
                 error.left(24));
        pushGeometry();
        return;
    }
    if (m_helperMode == QLatin1StringView("service")) {
        const QUrl page(event.value(QLatin1StringView("url")).toString().left(2048));
        m_pageUrl = page.scheme() == QLatin1StringView("https") && page.userInfo().isEmpty() ? page.toString() : QString();
        m_pageTitle = event.value(QLatin1StringView("title")).toString().simplified().left(200);
    }
    const bool wasReady = m_ready;
    m_ready = event.value(QLatin1StringView("ready")).toBool();
    const double position = event.value(QLatin1StringView("position")).toDouble();
    const double duration = event.value(QLatin1StringView("duration")).toDouble();
    const bool playing = event.value(QLatin1StringView("playing")).toBool();
    // A jump of the local position that time does not explain is a seek.
    const double elapsed = m_sinceLastPosition.isValid() ? m_sinceLastPosition.elapsed() / 1000.0 : 0;
    // A stall (buffering) only falls behind: it is not a seek, or one device
    // that buffers would pull the whole room back.
    const bool jumped = m_ready && wasReady
                        && (position > m_lastPosition + (m_playing ? elapsed : 0) + 2.5 || position < m_lastPosition - 1.0);
    m_sinceLastPosition.start();
    m_lastPosition = position;
    const bool changedPlaying = playing != m_playing;
    // The player had reached the play or pause this device asked for and then
    // changed: the person did it (also right after a catch-up seek).
    const bool own = changedPlaying && m_reached && m_commanded >= 0 && int(playing) != m_commanded;
    if (m_commanded >= 0 && int(playing) == m_commanded && m_sinceCommand.isValid() && m_sinceCommand.elapsed() >= settleMs)
        m_reached = true;
    m_playing = playing;
    m_position = std::isfinite(position) && position >= 0 ? position : 0;
    m_duration = std::isfinite(duration) && duration >= 0 ? duration : 0;
    emit progress();
    // The provider's own description of the track (SoundCloud: performer, cover, length).
    const QJsonObject meta = event.value(QLatin1StringView("meta")).toObject();
    if (!meta.isEmpty())
        m_room->applyLiveMedia(meta);
    if (m_ready && !wasReady) {
        setState(QStringLiteral("ready"));
        send({{QStringLiteral("op"), QStringLiteral("volume")}, {QStringLiteral("value"), m_volume}});
        pushGeometry();
        m_appliedStamp = -1;
        // A track the host just chose starts at once here; the room follows
        // when the server has the new track (publishStarted).
        if (m_room->takeAutoplay()) {
            m_suppress.start();
            command(true);
            send({{QStringLiteral("op"), QStringLiteral("play")}});
            m_publishStart = true;
            publishStarted();
            return;
        }
        applyServer();
        return;
    }
    QStringList events;
    for (const QJsonValue &value : event.value(QLatin1StringView("events")).toArray())
        events.append(value.toString());
    if (events.contains(QLatin1StringView("ended")) && m_room->playerControl() && m_repeat) {
        // Repeat: the same track from the start, for everyone.
        m_suppress.start();
        command(true);
        send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), 0}});
        send({{QStringLiteral("op"), QStringLiteral("play")}});
        publish(QStringLiteral("playing"), 0);
        return;
    }
    if (events.contains(QLatin1StringView("ended")) && m_room->playerControl() && m_room->ownMusic()) {
        // Playing for oneself: the next queued track here, none after the last.
        m_room->ownEnded();
        return;
    }
    if (events.contains(QLatin1StringView("ended")) && m_room->playerControl()) {
        const QVariantList queue = m_room->queue();
        if (!queue.isEmpty())
            m_room->playFromQueue(queue.first().toMap().value(QStringLiteral("id")).toString());
        return;
    }
    if (!m_ready || (suppressed() && !own))
        return;
    const QString room = m_room->playback();
    const bool roomPlaying = room == QLatin1StringView("playing");
    double expected = expectedPosition(room, m_room->playbackPosition(), m_receivedAt.isValid() ? m_receivedAt.elapsed() : 0);
    if (m_duration > 0)
        expected = std::min(expected, m_duration);
    if (m_room->playerControl()) {
        // A host's own actions in the provider's controls become the room's:
        // a seek away from where the room is, or a play or pause the room
        // does not have yet. A player that just starts (or stops) along with
        // the room is following it, and a jump that lands where the room is
        // (this device's own catch-up seek finishing late) is not a seek of
        // the room: publishing either would pull everyone back to it.
        const bool away = jumped && (room.isEmpty() || std::abs(m_position - expected) > (roomPlaying ? seekSeconds : pausedSeekSeconds));
        if (away || (changedPlaying && (room.isEmpty() || roomPlaying != m_playing))) {
            m_commanded = m_playing ? 1 : 0;
            m_reached = true;
            publish(m_playing ? QStringLiteral("playing") : QStringLiteral("paused"), m_position);
            return;
        }
    }
    if (room.isEmpty())
        return; // no shared timeline yet: independent until a host starts one
    follow(roomPlaying, expected, changedPlaying, jumped);
}

void PlayerController::follow(bool roomPlaying, double expected, bool changedPlaying, bool jumped)
{
    const bool member = !m_room->playerControl();
    // A member's own play or pause: the room's state comes back at once.
    if (roomPlaying != m_playing) {
        if (!member || (!changedPlaying && m_sinceRevert.isValid() && m_sinceRevert.elapsed() < revertGapMs))
            return;
        m_sinceRevert.start();
        m_suppress.start();
        command(roomPlaying);
        setRate(1);
        if (roomPlaying) {
            if (std::abs(expected - m_position) > seekSeconds) {
                m_measureLead = true;
                m_sinceDriftFix.start();
                send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), expected + m_lead}});
            }
            send({{QStringLiteral("op"), QStringLiteral("play")}});
        } else {
            send({{QStringLiteral("op"), QStringLiteral("pause")}});
        }
        return;
    }
    if (!roomPlaying) {
        // A member's seek while the room is paused goes back to the room's frame.
        if (member && jumped && std::abs(expected - m_position) > pausedSeekSeconds) {
            m_suppress.start();
            send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), expected}});
        }
        return;
    }
    const double drift = expected - m_position; // > 0: behind the room
    if (m_measureLead) {
        // The first sample after a seek: what the seek missed by is the lead, and whether it helped.
        m_measureLead = false;
        if (std::abs(drift) < seekSeconds)
            m_lead = std::clamp(m_lead + drift * 0.8, 0.0, 2.0);
        m_misses = std::abs(drift) > seekSeconds ? m_misses + 1 : 0;
    }
    if (std::abs(drift) > seekSeconds) {
        // A member who moved the player away comes back at once; otherwise seeks wait.
        const qint64 gap = std::min(maxFixGapMs, fixGapMs << std::min(m_misses, 3));
        const bool due = !m_sinceDriftFix.isValid() || m_sinceDriftFix.elapsed() >= gap;
        if (!due && !(member && jumped))
            return;
        m_sinceDriftFix.start();
        m_suppress.start();
        command(true);
        m_measureLead = true;
        setRate(1);
        send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), expected + m_lead}});
        return;
    }
    if (std::abs(drift) <= nudgeSeconds)
        m_misses = 0;
    if (std::abs(drift) > nudgeSeconds)
        setRate(1 + std::clamp(drift * 0.05, -0.1, 0.1));
    else if (std::abs(drift) < settledSeconds)
        setRate(1);
}

void PlayerController::setRate(double rate)
{
    rate = std::round(rate * 100) / 100;
    if (rate == m_rate)
        return;
    m_rate = rate;
    send({{QStringLiteral("op"), QStringLiteral("rate")}, {QStringLiteral("value"), rate}});
}

void PlayerController::applyServer()
{
    if (!m_ready)
        return;
    m_appliedStamp = m_room->playbackStamp();
    const QString state = m_room->playback();
    if (state.isEmpty())
        return; // no shared timeline yet: independent until a host starts one
    double expected = expectedPosition(state, m_room->playbackPosition(),
                                       m_receivedAt.isValid() ? m_receivedAt.elapsed() : 0);
    if (m_duration > 0)
        expected = std::min(expected, m_duration);
    m_suppress.start();
    setRate(1);
    const bool playing = state == QLatin1StringView("playing");
    command(playing);
    if (std::abs(expected - m_position) > (playing ? seekSeconds : pausedSeekSeconds)) {
        m_measureLead = playing;
        m_sinceDriftFix.start();
        send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), expected + (playing ? m_lead : 0)}});
    }
    send({{QStringLiteral("op"), playing ? QStringLiteral("play") : QStringLiteral("pause")}});
}

void PlayerController::publishStarted()
{
    if (!m_publishStart || !m_ready || m_room->sourcePending())
        return;
    m_publishStart = false;
    publish(QStringLiteral("playing"), std::max(0.0, m_position));
}

void PlayerController::publish(const QString &state, double position)
{
    if (!m_room->playerControl())
        return;
    if (m_room->steering()) {
        m_pendingState = state;
        m_pendingPosition = position;
        return;
    }
    m_room->setPlayback(state, std::max(0.0, position));
}

void PlayerController::togglePlay()
{
    if (!m_ready)
        return;
    const bool play = !m_playing;
    if (m_room->playerControl()) {
        // Apply locally at once; the published state comes back as an echo.
        m_suppress.start();
        command(play);
        publish(play ? QStringLiteral("playing") : QStringLiteral("paused"), m_position);
    } else if (!m_room->playback().isEmpty()) {
        return; // the room's timeline plays and pauses for its members
    }
    send({{QStringLiteral("op"), play ? QStringLiteral("play") : QStringLiteral("pause")}});
}

void PlayerController::seek(double seconds)
{
    if (!m_ready || !m_room->playerControl() || !std::isfinite(seconds))
        return;
    seconds = std::clamp(seconds, 0.0, m_duration > 0 ? m_duration : 172800.0);
    m_suppress.start();
    send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), seconds}});
    m_position = seconds;
    m_lastPosition = seconds;
    emit progress();
    publish(m_playing ? QStringLiteral("playing") : QStringLiteral("paused"), seconds);
}

} // namespace katsodi
