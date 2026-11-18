#include "presentation/MusicPlayerController.h"

#include "domain/Text.h"
#include "presentation/Preferences.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace katsodi {
namespace {

constexpr qsizetype maxEventLine = 16 * 1024;
constexpr int maxQueue = 500;

QVariantMap cleanTrack(const QVariantMap &track)
{
    return {{QStringLiteral("title"), track.value(QStringLiteral("title")).toString().left(200)},
            {QStringLiteral("artists"), track.value(QStringLiteral("artists")).toString().left(300)},
            {QStringLiteral("cover"), track.value(QStringLiteral("cover")).toString().left(2048)},
            {QStringLiteral("url"), track.value(QStringLiteral("url")).toString().left(2048)},
            {QStringLiteral("duration"), track.value(QStringLiteral("duration")).toInt()},
            {QStringLiteral("kind"), MusicPlayerController::playableKind(track.value(QStringLiteral("url")).toString())}};
}

} // namespace

MusicPlayerController::MusicPlayerController(Preferences *preferences, QUrl origin, QString helperPath, QObject *parent)
    : QObject(parent), m_preferences(preferences), m_origin(std::move(origin)), m_helperPath(std::move(helperPath))
{
    // The helper is stopped a minute after playback ends or pauses.
    m_idle.setSingleShot(true);
    m_idle.setInterval(60000);
    connect(&m_idle, &QTimer::timeout, this, [this]() {
        if (!m_playing)
            shutdown();
    });
}

MusicPlayerController::~MusicPlayerController() { shutdown(); }

QString MusicPlayerController::playableKind(const QString &url)
{
    const QString room = syncSource(url);
    if (room == QLatin1StringView("youtube") || room == QLatin1StringView("soundcloud"))
        return room;
    static const QRegularExpression spotify(
        QStringLiteral(R"(^https://open\.spotify\.com/(?:intl-[a-z]{2}/)?track/[A-Za-z0-9]{22}/?$)"));
    return spotify.match(url).hasMatch() ? QStringLiteral("spotify") : QString();
}

QVariantMap MusicPlayerController::current() const
{
    return m_index >= 0 && m_index < m_queue.size() ? m_queue.at(m_index).toMap() : QVariantMap();
}

bool MusicPlayerController::canSeek() const
{
    return m_ready && m_duration > 0;
}

bool MusicPlayerController::canVolume() const
{
    return current().value(QStringLiteral("kind")).toString() != QLatin1StringView("spotify");
}

void MusicPlayerController::setVolume(int value)
{
    value = std::clamp(value, 0, 100);
    if (value == m_volume)
        return;
    m_volume = value;
    emit volumeChanged();
    if (m_ready)
        send({{QStringLiteral("op"), QStringLiteral("volume")}, {QStringLiteral("value"), m_volume}});
}

void MusicPlayerController::setShuffle(bool value)
{
    if (value == m_shuffle)
        return;
    m_shuffle = value;
    // Shuffling reorders what is left; the current track stays where it is.
    if (value && m_index >= 0 && m_queue.size() > 1) {
        const QList<int> order = shuffledOrder(int(m_queue.size()), m_index, QRandomGenerator::global()->generate());
        QVariantList reordered;
        for (int i : order)
            reordered.append(m_queue.at(i));
        m_queue = reordered;
        m_index = 0;
    }
    emit changed();
}

void MusicPlayerController::cycleRepeat()
{
    m_repeat = m_repeat == QLatin1StringView("off") ? QStringLiteral("all")
               : m_repeat == QLatin1StringView("all") ? QStringLiteral("one")
                                                      : QStringLiteral("off");
    emit changed();
}

QList<int> MusicPlayerController::shuffledOrder(int count, int first, quint32 seed)
{
    QList<int> order;
    for (int i = 0; i < count; ++i)
        if (i != first)
            order.append(i);
    QRandomGenerator random(seed);
    for (qsizetype i = order.size() - 1; i > 0; --i)
        std::swap(order[i], order[random.bounded(int(i) + 1)]);
    if (first >= 0 && first < count)
        order.prepend(first);
    return order;
}

int MusicPlayerController::following(int index, int count, const QString &repeat, bool forward)
{
    if (count <= 0)
        return -1;
    if (repeat == QLatin1StringView("one"))
        return std::clamp(index, 0, count - 1);
    const int step = forward ? index + 1 : index - 1;
    if (step >= 0 && step < count)
        return step;
    if (repeat == QLatin1StringView("all"))
        return forward ? 0 : count - 1;
    return forward ? -1 : 0;
}

void MusicPlayerController::attach(QWindow *window)
{
    if (window == m_window)
        return;
    shutdown(); // the helper is a child of one window
    m_window = window;
}

void MusicPlayerController::playList(const QVariantList &tracks, int start, bool shuffled)
{
    QVariantList cleaned;
    int startIn = -1;
    for (int i = 0; i < tracks.size() && cleaned.size() < maxQueue; ++i) {
        const QVariantMap track = cleanTrack(tracks.at(i).toMap());
        if (track.value(QStringLiteral("kind")).toString().isEmpty())
            continue; // no player for this provider
        if (i == start)
            startIn = int(cleaned.size());
        cleaned.append(track);
    }
    if (cleaned.isEmpty())
        return;
    if (startIn < 0)
        startIn = shuffled ? int(QRandomGenerator::global()->bounded(int(cleaned.size()))) : 0;
    m_queue = cleaned;
    m_index = startIn;
    m_shuffle = false;
    if (shuffled)
        setShuffle(true);
    m_wantPlay = true;
    load();
}

void MusicPlayerController::playAt(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    m_index = index;
    m_wantPlay = true;
    load();
}

void MusicPlayerController::playNext(const QVariantMap &track)
{
    const QVariantMap cleaned = cleanTrack(track);
    if (cleaned.value(QStringLiteral("kind")).toString().isEmpty() || m_queue.size() >= maxQueue)
        return;
    if (m_index < 0) {
        playList({cleaned}, 0);
        return;
    }
    m_queue.insert(m_index + 1, cleaned);
    emit changed();
}

void MusicPlayerController::enqueue(const QVariantList &tracks)
{
    if (m_index < 0) {
        playList(tracks, 0);
        return;
    }
    for (const QVariant &item : tracks) {
        if (m_queue.size() >= maxQueue)
            break;
        const QVariantMap track = cleanTrack(item.toMap());
        if (!track.value(QStringLiteral("kind")).toString().isEmpty())
            m_queue.append(track);
    }
    emit changed();
}

void MusicPlayerController::togglePlay()
{
    if (m_index < 0)
        return;
    if (!m_helper) { // stopped while idle: start the same track again
        m_wantPlay = true;
        load();
        return;
    }
    if (!m_ready)
        return;
    m_wantPlay = !m_playing;
    send({{QStringLiteral("op"), m_playing ? QStringLiteral("pause") : QStringLiteral("play")}});
}

void MusicPlayerController::next()
{
    const int to = following(m_index, int(m_queue.size()), m_repeat == QLatin1StringView("one") ? QStringLiteral("all") : m_repeat, true);
    if (to >= 0)
        playAt(to);
}

void MusicPlayerController::previous()
{
    // Past the first seconds, "previous" restarts the track, as players do.
    if (m_position > 4 && canSeek()) {
        seek(0);
        return;
    }
    const int to = following(m_index, int(m_queue.size()), m_repeat == QLatin1StringView("one") ? QStringLiteral("all") : m_repeat, false);
    playAt(std::max(0, to));
}

void MusicPlayerController::seek(double seconds)
{
    if (!canSeek() || !std::isfinite(seconds))
        return;
    seconds = std::clamp(seconds, 0.0, m_duration);
    m_position = seconds;
    emit progress();
    send({{QStringLiteral("op"), QStringLiteral("seek")}, {QStringLiteral("position"), seconds}});
}

void MusicPlayerController::stop()
{
    m_queue.clear();
    m_index = -1;
    shutdown();
    m_position = m_duration = 0;
    setState(QStringLiteral("off"));
    emit progress();
    emit changed();
}

void MusicPlayerController::finished()
{
    const int to = following(m_index, int(m_queue.size()), m_repeat, true);
    if (to < 0) {
        m_wantPlay = false;
        m_playing = false;
        emit progress();
        m_idle.start();
        return;
    }
    playAt(to);
}

void MusicPlayerController::load()
{
    const QVariantMap track = current();
    if (track.isEmpty() || !available() || !m_window)
        return;
    m_idle.stop();
    ensureHelper();
    m_ready = false;
    m_playing = false;
    m_position = 0;
    m_duration = track.value(QStringLiteral("duration")).toDouble();
    ++m_generation;
    setState(QStringLiteral("loading"));
    emit changed();
    emit progress();
    send({{QStringLiteral("op"), QStringLiteral("load")},
          {QStringLiteral("generation"), double(m_generation)},
          {QStringLiteral("kind"), track.value(QStringLiteral("kind")).toString()},
          {QStringLiteral("source"), track.value(QStringLiteral("url")).toString()},
          {QStringLiteral("controls"), false}});
    // A track that never becomes ready is reported and skipped, instead of
    // "Loading" forever.
    const qint64 generation = m_generation;
    QTimer::singleShot(25000, this, [this, generation]() {
        if (generation != m_generation || m_ready)
            return;
        setState(QStringLiteral("error"), QStringLiteral("tuneError"));
        if (m_index + 1 < m_queue.size())
            playAt(m_index + 1);
    });
}

void MusicPlayerController::ensureHelper()
{
    if (m_helper)
        return;
    m_helper = new QProcess(this);
    m_helper->setProgram(m_helperPath);
    m_helper->setArguments({QStringLiteral("--origin"), m_origin.toString(QUrl::RemovePath | QUrl::StripTrailingSlash),
                            QStringLiteral("--parent"), QString::number(quintptr(m_window->winId())),
                            QStringLiteral("--mode"), QStringLiteral("music")});
    m_helper->setProcessChannelMode(QProcess::SeparateChannels);
    m_helper->setStandardErrorFile(QProcess::nullDevice());
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (m_preferences->lowResources())
        environment.insert(QStringLiteral("KATSODI_PLAYER_LOW"), QStringLiteral("1"));
    m_helper->setProcessEnvironment(environment);
    connect(m_helper, &QProcess::readyReadStandardOutput, this, &MusicPlayerController::readEvents);
    connect(m_helper, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_helper->deleteLater();
        m_helper = nullptr;
        m_ready = m_playing = false;
        emit progress();
        setState(QStringLiteral("error"), QStringLiteral("playerCrashed"));
    });
    connect(m_helper, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_helper->deleteLater();
            m_helper = nullptr;
            setState(QStringLiteral("error"), QStringLiteral("playerUnavailable"));
        }
    });
    m_helper->start();
    // Only the sound is used: the player stays a tiny window outside the
    // visible part of the app window.
    send({{QStringLiteral("op"), QStringLiteral("geometry")},
          {QStringLiteral("x"), -400}, {QStringLiteral("y"), -400}, {QStringLiteral("w"), 320}, {QStringLiteral("h"), 180}});
    send({{QStringLiteral("op"), QStringLiteral("visible")}, {QStringLiteral("value"), true}});
}

void MusicPlayerController::shutdown()
{
    m_idle.stop();
    if (!m_helper)
        return;
    QProcess *helper = std::exchange(m_helper, nullptr);
    disconnect(helper, nullptr, this, nullptr);
    helper->closeWriteChannel();
    if (!helper->waitForFinished(2000))
        helper->kill();
    helper->waitForFinished(1000);
    delete helper;
    m_ready = m_playing = false;
    emit progress();
}

void MusicPlayerController::send(const QJsonObject &command)
{
    if (!m_helper || m_helper->state() == QProcess::NotRunning)
        return;
    m_helper->write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
}

void MusicPlayerController::readEvents()
{
    m_buffer += m_helper->readAllStandardOutput();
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

void MusicPlayerController::handle(const QJsonObject &event)
{
    const QString kind = event.value(QLatin1StringView("ev")).toString();
    if (kind == QLatin1StringView("error")) {
        setState(QStringLiteral("error"), QStringLiteral("playerFailed"));
        return;
    }
    if (kind != QLatin1StringView("state")
        || qint64(event.value(QLatin1StringView("generation")).toDouble()) != m_generation)
        return;
    const QString error = event.value(QLatin1StringView("error")).toString();
    if (!error.isEmpty()) {
        m_ready = false;
        setState(QStringLiteral("error"), error == QLatin1StringView("embed_blocked") ? QStringLiteral("playerBlocked")
                                                                                      : QStringLiteral("playerFailed"));
        // A track that cannot play is skipped after a moment.
        const qint64 generation = m_generation;
        QTimer::singleShot(2500, this, [this, generation]() {
            if (generation == m_generation && m_index + 1 < m_queue.size())
                playAt(m_index + 1);
        });
        return;
    }
    const bool wasReady = m_ready;
    m_ready = event.value(QLatin1StringView("ready")).toBool();
    const double position = event.value(QLatin1StringView("position")).toDouble();
    const double duration = event.value(QLatin1StringView("duration")).toDouble();
    m_playing = event.value(QLatin1StringView("playing")).toBool();
    m_position = std::isfinite(position) && position >= 0 ? position : 0;
    if (std::isfinite(duration) && duration > 0)
        m_duration = duration;
    if (m_playing)
        m_idle.stop();
    else if (!m_idle.isActive())
        m_idle.start();
    emit progress();
    if (m_ready && !wasReady) {
        setState(QStringLiteral("ready"));
        emit changed();
        if (canVolume())
            send({{QStringLiteral("op"), QStringLiteral("volume")}, {QStringLiteral("value"), m_volume}});
        if (m_wantPlay)
            send({{QStringLiteral("op"), QStringLiteral("play")}});
        return;
    }
    for (const QJsonValue &value : event.value(QLatin1StringView("events")).toArray())
        if (value.toString() == QLatin1StringView("ended")) {
            finished();
            return;
        }
}

void MusicPlayerController::setState(const QString &state, const QString &errorKey)
{
    if (m_state == state && m_errorKey == errorKey)
        return;
    m_state = state;
    m_errorKey = errorKey;
    emit changed();
}

} // namespace katsodi
