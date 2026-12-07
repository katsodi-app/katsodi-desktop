#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>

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
    /** `site`: the public website, whose pictures and room pages Discord shows. */
    DiscordPresence(Preferences *preferences, RoomController *room, MusicPlayerController *music, Strings *strings,
                    FandomModel *fandoms, const QUrl &site, QObject *parent = nullptr);
    ~DiscordPresence() override;

    bool configured() const { return !m_clientId.isEmpty(); }
    bool connected() const { return m_ready; }

    /** What the activity shows. Empty `kind`: nothing to show. */
    struct Snapshot {
        QString kind;        // "music", "room" or ""
        QString title;       // track title or room name
        QString subtitle;    // artists, or the room's description, fandom or source
        QString people;      // "Hanging out with 3 friends" (rooms; empty when alone)
        QString cover;       // https picture: the track's cover or the fandom's art
        QString link;        // https page of the track or the room (first button)
        QString linkLabel;   // that button's text
        QString avatar;      // https picture of the person (small circle)
        QString avatarText;  // its hover text
        bool privateRoom = false;
        bool playing = false;
        double position = 0, duration = 0; // seconds, music only
    };
    /** Texts and addresses that do not depend on what is playing. */
    struct Texts {
        QString privateRoom;  // "Private room"
        QString appName;      // hover text of the large picture without a cover
        QString siteLabel;    // second button
        QString siteUrl;      // https://katsodi.watch/
        QString logo;         // https picture when there is no cover
        QString roomCover;    // https picture of a room without a fandom
    };
    /** The activity payload for Discord's SET_ACTIVITY, or null to clear. */
    static QJsonObject activity(const Snapshot &snapshot, const Texts &texts, qint64 nowMs, qint64 roomSinceMs);
    /** One IPC frame: opcode, little-endian length, JSON. */
    static QByteArray frame(int opcode, const QJsonObject &body);
    /** "with n friends" in the language's plural form ({n} filled in). */
    static QString friendsText(int count, const QString &locale, const QString &one, const QString &many);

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
    QUrl m_site;
    // The Discord account's own avatar and name, from Discord's READY.
    QString m_avatar, m_avatarName;
    QLocalSocket m_socket;
    QByteArray m_buffer;
    int m_pipe = 0;
    QStringList m_names;
    bool m_ready = false;
    QTimer m_debounce, m_retry;
    QElapsedTimer m_sinceSent;
    QByteArray m_lastSent;
    QString m_roomKey;
    qint64 m_roomSince = 0;
};

} // namespace katsodi
