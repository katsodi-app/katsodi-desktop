#include "presentation/DiscordPresence.h"

#include "presentation/FandomModel.h"
#include "presentation/MusicPlayerController.h"
#include "presentation/Preferences.h"
#include "presentation/RoomController.h"
#include "presentation/Strings.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QtEndian>

#ifndef KATSODI_DISCORD_CLIENT_ID
#  define KATSODI_DISCORD_CLIENT_ID ""
#endif

namespace katsodi {
namespace {

// Discord accepts five activity updates per 20 seconds.
constexpr int minimumGapMs = 4000;
constexpr int debounceMs = 1500;
// The image key uploaded to the Discord application's Rich Presence art.
const char *const logoKey = "katsodi";

QString clip(const QString &text, int max)
{
    const QString trimmed = text.simplified();
    // Discord wants 2-128 characters.
    if (trimmed.size() < 2)
        return trimmed.isEmpty() ? QString() : trimmed + QStringLiteral(" ");
    return trimmed.size() <= max ? trimmed : trimmed.left(max - 1) + QChar(0x2026);
}

bool validClientId(const QString &id)
{
    if (id.size() < 15 || id.size() > 22)
        return false;
    for (const QChar c : id)
        if (!c.isDigit())
            return false;
    return true;
}

} // namespace

DiscordPresence::DiscordPresence(Preferences *preferences, RoomController *room, MusicPlayerController *music,
                                 Strings *strings, FandomModel *fandoms, QObject *parent)
    : QObject(parent), m_preferences(preferences), m_room(room), m_music(music), m_strings(strings), m_fandoms(fandoms)
{
    const QString id = qEnvironmentVariable("KATSODI_DISCORD_CLIENT_ID", QStringLiteral(KATSODI_DISCORD_CLIENT_ID));
    if (validClientId(id))
        m_clientId = id;

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(debounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &DiscordPresence::push);
    // Discord may start (or restart) after the app.
    m_retry.setInterval(20000);
    connect(&m_retry, &QTimer::timeout, this, &DiscordPresence::connectClient);

    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        m_buffer.clear();
        m_socket.write(frame(0, {{QStringLiteral("v"), 1}, {QStringLiteral("client_id"), m_clientId}}));
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, &DiscordPresence::readFrames);
    connect(&m_socket, &QLocalSocket::disconnected, this, &DiscordPresence::dropConnection);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        if (m_ready) {
            dropConnection();
            return;
        }
        // Try the next pipe; after the last one, wait for the retry timer.
        if (++m_pipe < 10)
            QTimer::singleShot(0, this, [this] { m_socket.abort(); m_socket.connectToServer(QStringLiteral("discord-ipc-%1").arg(m_pipe)); });
    });

    connect(m_room, &RoomController::stateChanged, this, &DiscordPresence::schedule);
    connect(m_room, &RoomController::roomChanged, this, &DiscordPresence::schedule);
    connect(m_music, &MusicPlayerController::changed, this, &DiscordPresence::schedule);
    connect(m_music, &MusicPlayerController::progress, this, &DiscordPresence::schedule);
    connect(m_strings, &Strings::changed, this, &DiscordPresence::schedule);
    connect(m_preferences, &Preferences::sharingChanged, this, [this] {
        if (!m_preferences->discordActivity() && m_ready) {
            // Clear what was shown, then let go of Discord.
            m_socket.write(frame(1, {{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")},
                                     {QStringLiteral("args"), QJsonObject{{QStringLiteral("pid"), qint64(QCoreApplication::applicationPid())}}},
                                     {QStringLiteral("nonce"), QUuid::createUuid().toString(QUuid::WithoutBraces)}}));
            m_socket.flush();
            m_socket.disconnectFromServer();
        }
        m_lastSent.clear();
        schedule();
    });

    if (configured()) {
        m_retry.start();
        connectClient();
    }
}

DiscordPresence::~DiscordPresence()
{
    m_socket.disconnect(this);
    m_socket.abort();
}

QByteArray DiscordPresence::frame(int opcode, const QJsonObject &body)
{
    const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QByteArray out(8, Qt::Uninitialized);
    qToLittleEndian<qint32>(opcode, out.data());
    qToLittleEndian<qint32>(qint32(json.size()), out.data() + 4);
    return out + json;
}

QJsonObject DiscordPresence::activity(const Snapshot &s, const QString &privateText, const QString &largeText,
                                      qint64 nowMs, qint64 roomSinceMs)
{
    if (s.kind.isEmpty())
        return {};
    QJsonObject assets{{QStringLiteral("large_image"), QString::fromLatin1(logoKey)},
                       {QStringLiteral("large_text"), clip(largeText, 128)}};
    QJsonObject out;
    if (s.kind == QLatin1StringView("music")) {
        out.insert(QStringLiteral("type"), 2); // Listening
        out.insert(QStringLiteral("details"), clip(s.title, 128));
        if (!s.subtitle.isEmpty())
            out.insert(QStringLiteral("state"), clip(s.subtitle, 128));
        const QUrl cover(s.cover);
        if (cover.isValid() && cover.scheme() == QLatin1StringView("https") && s.cover.size() <= 256)
            assets.insert(QStringLiteral("large_image"), s.cover);
        if (s.playing && s.duration > 0) {
            const qint64 start = nowMs - qint64(s.position * 1000);
            // Whole seconds, so progress ticks do not count as changes.
            out.insert(QStringLiteral("timestamps"),
                       QJsonObject{{QStringLiteral("start"), start / 1000 * 1000},
                                   {QStringLiteral("end"), (start + qint64(s.duration * 1000)) / 1000 * 1000}});
        }
    } else {
        out.insert(QStringLiteral("type"), 3); // Watching
        // A private room says only that.
        out.insert(QStringLiteral("details"), clip(s.privateRoom ? privateText : s.title, 128));
        if (!s.privateRoom && !s.subtitle.isEmpty())
            out.insert(QStringLiteral("state"), clip(s.subtitle, 128));
        if (roomSinceMs > 0)
            out.insert(QStringLiteral("timestamps"), QJsonObject{{QStringLiteral("start"), roomSinceMs}});
    }
    out.insert(QStringLiteral("assets"), assets);
    return out;
}

DiscordPresence::Snapshot DiscordPresence::snapshot() const
{
    Snapshot s;
    // Music being played wins over the room around it.
    if (m_music->index() >= 0 && m_music->playing()) {
        const QVariantMap track = m_music->current();
        s.kind = QStringLiteral("music");
        s.title = track.value(QStringLiteral("title")).toString();
        s.subtitle = track.value(QStringLiteral("artists")).toString();
        s.cover = track.value(QStringLiteral("cover")).toString();
        s.playing = true;
        s.position = m_music->position();
        s.duration = m_music->duration();
        if (!s.title.isEmpty())
            return s;
        s = {};
    }
    if (m_room->joined() && !m_room->closed() && !m_room->name().isEmpty()) {
        s.kind = QStringLiteral("room");
        s.privateRoom = m_room->visibility() != QLatin1StringView("public");
        s.title = m_room->name();
        if (!m_room->fandomId().isEmpty())
            s.subtitle = m_fandoms->nameOf(m_room->fandomId());
        if (s.subtitle.isEmpty() && !m_room->source().isEmpty())
            s.subtitle = QUrl(m_room->source()).host().remove(QRegularExpression(QStringLiteral("^www\\.")));
    }
    return s;
}

void DiscordPresence::schedule()
{
    if (configured() && !m_debounce.isActive())
        m_debounce.start(std::max(debounceMs, m_sinceSent.isValid() ? int(minimumGapMs - m_sinceSent.elapsed()) : 0));
}

void DiscordPresence::push()
{
    if (!m_preferences->discordActivity())
        return;
    if (!m_ready) {
        connectClient();
        return;
    }
    const Snapshot s = snapshot();
    const QString key = s.kind == QLatin1StringView("room") ? m_room->roomId() : QString();
    if (key != m_roomKey) {
        m_roomKey = key;
        m_roomSince = key.isEmpty() ? 0 : QDateTime::currentMSecsSinceEpoch();
    }
    const QJsonObject value = activity(s, m_strings->text(QStringLiteral("discordPrivateRoom")),
                                       m_strings->text(QStringLiteral("discordLargeText")),
                                       QDateTime::currentMSecsSinceEpoch(), m_roomSince);
    const QByteArray encoded = QJsonDocument(value).toJson(QJsonDocument::Compact);
    if (encoded == m_lastSent)
        return;
    QJsonObject args{{QStringLiteral("pid"), qint64(QCoreApplication::applicationPid())}};
    if (!value.isEmpty())
        args.insert(QStringLiteral("activity"), value);
    m_socket.write(frame(1, {{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")},
                             {QStringLiteral("args"), args},
                             {QStringLiteral("nonce"), QUuid::createUuid().toString(QUuid::WithoutBraces)}}));
    m_lastSent = encoded;
    m_sinceSent.start();
}

void DiscordPresence::connectClient()
{
    if (!configured() || !m_preferences->discordActivity() || m_socket.state() != QLocalSocket::UnconnectedState)
        return;
    m_pipe = 0;
    m_socket.connectToServer(QStringLiteral("discord-ipc-0"));
}

void DiscordPresence::readFrames()
{
    m_buffer += m_socket.readAll();
    while (m_buffer.size() >= 8) {
        const int opcode = qFromLittleEndian<qint32>(m_buffer.constData());
        const int length = qFromLittleEndian<qint32>(m_buffer.constData() + 4);
        if (length < 0 || length > 64 * 1024) {
            m_socket.abort();
            return;
        }
        if (m_buffer.size() < 8 + length)
            return;
        const QJsonObject body = QJsonDocument::fromJson(m_buffer.mid(8, length)).object();
        m_buffer.remove(0, 8 + length);
        if (opcode == 3) { // ping
            m_socket.write(frame(4, body));
        } else if (opcode == 2) { // closed by Discord (e.g. an unknown application id)
            m_socket.disconnectFromServer();
            return;
        } else if (opcode == 1 && body.value(QStringLiteral("evt")).toString() == QLatin1StringView("ERROR")) {
            // A refused activity (bad field); the message is Discord's own.
            qWarning("Discord activity refused: %s",
                     qPrintable(body.value(QStringLiteral("data")).toObject().value(QStringLiteral("message")).toString().left(200)));
        } else if (opcode == 1 && body.value(QStringLiteral("evt")).toString() == QLatin1StringView("READY")) {
            m_ready = true;
            m_lastSent.clear();
            emit connectedChanged();
            schedule();
        }
    }
}

void DiscordPresence::dropConnection()
{
    m_buffer.clear();
    m_lastSent.clear();
    if (m_ready) {
        m_ready = false;
        emit connectedChanged();
    }
}

} // namespace katsodi
