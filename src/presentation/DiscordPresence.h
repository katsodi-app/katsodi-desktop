#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QTimer>

namespace katsodi {

class Preferences;
class RoomController;
class MusicPlayerController;
class Strings;
class FandomModel;

/**
 * Discord activity ("Rich Presence") through the local Discord client's
 * IPC pipe (discord-ipc-0…9): the track being listened to, or the room
 * being watched in. A public room shows its name and what it plays; a
 * private room shows only that it is private. Nothing is sent when it is
 * turned off in the settings, when Discord is not running, or when the
 * build has no Discord application id (KATSODI_DISCORD_CLIENT_ID).
 */
class DiscordPresence : public QObject {
    Q_OBJECT
    /** The build (or the environment) has a Discord application id. */
    Q_PROPERTY(bool configured READ configured CONSTANT)
    /** Connected to a running Discord client. */
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
public:
    DiscordPresence(Preferences *preferences, RoomController *room, MusicPlayerController *music, Strings *strings,
                    FandomModel *fandoms, QObject *parent = nullptr);
    ~DiscordPresence() override;

    bool configured() const { return !m_clientId.isEmpty(); }
    bool connected() const { return m_ready; }

    /** What the activity shows. Empty `kind`: nothing to show. */
    struct Snapshot {
        QString kind;        // "music", "room" or ""
        QString title;       // track title or room name
        QString subtitle;    // artists, or the fandom / source of a room
        QString cover;       // https image of the track, if any
        bool privateRoom = false;
        bool playing = false;
        double position = 0, duration = 0; // seconds, music only
    };
    /** The activity payload for Discord's SET_ACTIVITY, or null to clear. */
    static QJsonObject activity(const Snapshot &snapshot, const QString &privateText, const QString &largeText,
                                qint64 nowMs, qint64 roomSinceMs);
    /** One IPC frame: opcode, little-endian length, JSON. */
    static QByteArray frame(int opcode, const QJsonObject &body);

signals:
    void connectedChanged();

private:
    Snapshot snapshot() const;
    void schedule();
    void push();
    void connectClient();
    void readFrames();
    void dropConnection();

    Preferences *m_preferences;
    RoomController *m_room;
    MusicPlayerController *m_music;
    Strings *m_strings;
    FandomModel *m_fandoms;
    QString m_clientId;
    QLocalSocket m_socket;
    QByteArray m_buffer;
    int m_pipe = 0;
    bool m_ready = false;
    QTimer m_debounce, m_retry;
    QElapsedTimer m_sinceSent;
    QByteArray m_lastSent;
    QString m_roomKey;
    qint64 m_roomSince = 0;
};

} // namespace katsodi
