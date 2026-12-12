#pragma once
#include "domain/Records.h"
#include "presentation/ChatModel.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QSet>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class QImage;
class QNetworkAccessManager;

namespace katsodi {

class ApiClient;
class Session;
class Preferences;
class Strings;

/**
 * Owns one open shared room: the authorized snapshot (polled with message
 * deltas), chat, members, joining, sending and the occupancy ping. Opening
 * another room or closing it cancels all of the previous room's work; late
 * answers carry a generation number and are dropped.
 */
class RoomController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString roomId READ roomId NOTIFY roomChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY stateChanged)
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)
    Q_PROPERTY(QString description READ description NOTIFY stateChanged)
    Q_PROPERTY(QString format READ format NOTIFY stateChanged)
    Q_PROPERTY(QString visibility READ visibility NOTIFY stateChanged)
    Q_PROPERTY(QString source READ source NOTIFY stateChanged)
    Q_PROPERTY(QString fandomId READ fandomId NOTIFY stateChanged)
    Q_PROPERTY(bool joined READ joined NOTIFY stateChanged)
    Q_PROPERTY(bool closed READ closed NOTIFY stateChanged)
    Q_PROPERTY(QString role READ role NOTIFY stateChanged)
    Q_PROPERTY(QVariantList members READ members NOTIFY stateChanged)
    /** Bots in the room now: [{ id, name, username, initials, fandom }] (fandom rooms). */
    Q_PROPERTY(QVariantList bots READ bots NOTIFY stateChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendChanged)
    Q_PROPERTY(bool joining READ joining NOTIFY sendChanged)
    Q_PROPERTY(QString actionErrorKey READ actionErrorKey NOTIFY sendChanged)
    Q_PROPERTY(ChatModel *chat READ chat CONSTANT)
    Q_PROPERTY(QVariantList queue READ queue NOTIFY stateChanged)
    /** "playing", "paused" or "" (not started / no synchronized timeline). */
    Q_PROPERTY(QString playback READ playback NOTIFY stateChanged)
    /** Seconds into the source at the moment of the last snapshot, estimated. */
    Q_PROPERTY(double playbackPosition READ playbackPosition NOTIFY stateChanged)
    Q_PROPERTY(bool queueing READ queueing NOTIFY sendChanged)
    /** Owner or moderator: may play from the queue and steer the shared timeline. */
    Q_PROPERTY(bool canControl READ canControl NOTIFY stateChanged)
    /** "youtube", "vimeo", "soundcloud" or "" for the current source. */
    Q_PROPERTY(QString syncKind READ syncKind NOTIFY stateChanged)
    /** A source that only embeds (Spotify, VK): its player address, played by each person on their own. */
    Q_PROPERTY(QString embedUrl READ embedUrl NOTIFY stateChanged)
    Q_PROPERTY(QString embedProvider READ embedProvider NOTIFY stateChanged)
    Q_PROPERTY(QString embedKind READ embedKind NOTIFY stateChanged)
    /** What plays, from the provider's oEmbed (as on the website): title, author, https cover. */
    Q_PROPERTY(QVariantMap media READ media NOTIFY stateChanged)
    /**
     * The "add to room" link check (server: POST /rooms/<id>/resolve, the
     * shared registry in src/lib/media-support.ts): { state: "" | "checking"
     * | "done" | "network", status, statusKey, providerName, typeKey, title,
     * author, cover, clients: [{ labelKey, supportKey, here }], limits:
     * [keys], facts: [{ key, value } | { text }], factsKey, url, canAdd,
     * openSite }. Keys are `native` string ids; facts come from the
     * server scan of an unreviewed page or a stream.
     */
    Q_PROPERTY(QVariantMap linkCheck READ linkCheck NOTIFY linkCheckChanged)
    /** Server time of the last timeline change, ms since epoch (0 = none). */
    Q_PROPERTY(qint64 playbackStamp READ playbackStamp NOTIFY stateChanged)
    Q_PROPERTY(bool steering READ steering NOTIFY sendChanged)
    /** The room's current link demo: "pending", "live", "paused" or "". */
    Q_PROPERTY(QString demoStatus READ demoStatus NOTIFY stateChanged)
    Q_PROPERTY(QString demoUrl READ demoUrl NOTIFY stateChanged)
    Q_PROPERTY(QString demoUserName READ demoUserName NOTIFY stateChanged)
    Q_PROPERTY(QString demoPausedByName READ demoPausedByName NOTIFY stateChanged)
    /** The demo is the viewer's own (request or presentation). */
    Q_PROPERTY(bool demoMine READ demoMine NOTIFY stateChanged)
    /** The presenter's account id (their identity in the demo room). */
    Q_PROPERTY(QString demoUserId READ demoUserId NOTIFY stateChanged)
    /** A host opened the demo channel to every member (drawing / control). */
    Q_PROPERTY(bool demoChannelOpen READ demoChannelOpen NOTIFY stateChanged)
    Q_PROPERTY(QString viewerId READ viewerId NOTIFY roomChanged)
    /** Owner only: live invitations [{ id, expires, uses, maxUses }]. */
    Q_PROPERTY(QVariantList invites READ invites NOTIFY stateChanged)
    /** The invitation just issued: { id, token, link } (link may be empty). */
    Q_PROPERTY(QVariantMap issuedInvite READ issuedInvite NOTIFY sendChanged)
    Q_PROPERTY(bool moderating READ moderating NOTIFY sendChanged)
    /** Grows whenever more queue items got their details (track()). */
    Q_PROPERTY(int tracksVersion READ tracksVersion NOTIFY tracksChanged)
    /** The source is a playlist or album (Spotify, YouTube, a SoundCloud set). */
    Q_PROPERTY(bool sourceIsPlaylist READ sourceIsPlaylist NOTIFY stateChanged)
    /** The last playlist import: { added, found, capped } (empty before one). */
    Q_PROPERTY(QVariantMap lastImport READ lastImport NOTIFY sendChanged)
    /** Tracks that played before the current one in this session, newest first: [{ url, media }]. */
    Q_PROPERTY(QVariantList history READ history NOTIFY stateChanged)
    /** The playlist loaded into this music room on this device: { title, cover, owner } or empty. */
    Q_PROPERTY(QVariantMap playlist READ playlist NOTIFY stateChanged)
    /**
     * The current track's lyrics (LRCLIB through the server):
     * { state: "loading" | "ready" | "none", synced: [{ time, text }], plain }.
     */
    Q_PROPERTY(QVariantMap lyrics READ lyrics NOTIFY lyricsChanged)
    /** Messages may answer another (the server sends reply_to: migration 3000). */
    Q_PROPERTY(bool repliesAvailable READ repliesAvailable NOTIFY stateChanged)
    /** A queued link's details (its info button): { itemId, ...linkCheck's shape } or empty. */
    Q_PROPERTY(QVariantMap queueInfo READ queueInfo NOTIFY queueInfoChanged)
    /** "Open on each device": the room's website, loaded by each device itself ("" = none). */
    Q_PROPERTY(QString siteUrl READ siteUrl NOTIFY stateChanged)
    /** The server has the room website feature (its migration is applied). */
    Q_PROPERTY(bool siteAvailable READ siteAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool siteSaving READ siteSaving NOTIFY sendChanged)
    // Music rooms (migration 3400): "synced" (one shared player) or "own"
    // (the queue is shared, everyone plays tracks for themselves).
    Q_PROPERTY(QString musicMode READ musicMode NOTIFY stateChanged)
    Q_PROPERTY(bool ownMusic READ ownMusic NOTIFY stateChanged)
    // "Own": the queue item playing on this device (empty: none, or a link no longer queued).
    Q_PROPERTY(QString ownItem READ ownItem NOTIFY stateChanged)
    // Who drives this device's player: a host, or anyone in an "own" music room.
    Q_PROPERTY(bool playerControl READ playerControl NOTIFY stateChanged)
    Q_PROPERTY(bool musicModeSaving READ musicModeSaving NOTIFY sendChanged)
    // Music rooms (migration 3500): members add and play tracks (true), or only
    // the hosts do. canAddQueue: whether this person adds to the queue now.
    Q_PROPERTY(bool membersQueue READ membersQueue NOTIFY stateChanged)
    Q_PROPERTY(bool canAddQueue READ canAddQueue NOTIFY stateChanged)
public:
    RoomController(ApiClient *api, Session *session, Preferences *preferences, QObject *parent = nullptr);
    /** Interface text, for guest bots' names in the chosen language (src/lib/bot-names.ts). */
    void setStrings(Strings *strings) { m_strings = strings; }

    QString roomId() const { return m_roomId; }
    bool loading() const { return m_loading; }
    QString errorKey() const { return m_errorKey; }
    QString name() const { return m_room.name; }
    QString description() const { return m_room.description; }
    QString format() const { return m_room.format; }
    QString visibility() const { return m_room.visibility; }
    /** What plays on this device: the room's source, or in an "own" music room this device's own track. */
    QString source() const { return playing(); }
    QString fandomId() const { return m_room.fandomId; }
    bool joined() const { return m_joined; }
    bool closed() const { return m_room.closed; }
    QString role() const { return m_role; }
    QVariantList members() const { return m_members; }
    bool sending() const { return m_sending; }
    bool joining() const { return m_joining; }
    QString actionErrorKey() const { return m_actionErrorKey; }
    ChatModel *chat() { return &m_chat; }
    QVariantList queue() const { return m_queue; }
    QString playback() const { return m_playback; }
    double playbackPosition() const { return m_playbackPosition; }
    bool queueing() const { return m_queueing; }
    bool canControl() const;
    bool playerControl() const;
    QString syncKind() const;
    QString musicMode() const { return m_room.musicMode; }
    bool ownMusic() const;
    QString ownItem() const;
    bool musicModeSaving() const { return m_musicModeSaving; }
    bool membersQueue() const { return m_room.membersQueue; }
    bool canAddQueue() const;
    /** Owner and moderators of a music room: "synced" or "own" for everyone. */
    Q_INVOKABLE void setMusicMode(const QString &mode);
    /** Owner/moderator: whether members add and play tracks (migration 3500). */
    Q_INVOKABLE void setMembersQueue(bool open);
    /** "Own": plays a queued link on this device only. */
    Q_INVOKABLE void playOwn(const QString &itemId);
    /** A queued track: for everyone (hosts) or, in an "own" music room, for this device. */
    Q_INVOKABLE void playItem(const QString &itemId);
    /** "Next": the queue's first (hosts) or, in an "own" music room, the next one here (wrapping). */
    Q_INVOKABLE void playNext();
    /** "Own": the track ended; the next one from the queue, none after the last. */
    void ownEnded();
    /**
     * The queue's track after [item] ({ id, url }): after the last one the
     * first ([wrap]) or an empty map (stop). Public for tests.
     */
    static QVariantMap nextOwnTrack(const QVariantList &queue, const QString &item, bool wrap);
    QString embedUrl() const { return m_embedUrl; }
    QString embedProvider() const { return m_embedProvider; }
    // "page" for a player found on a public page (sandboxed, per person),
    // otherwise "embed".
    QString embedKind() const { return m_embedKind; }
    QVariantMap media() const { return m_media; }
    /** The details a player answer carries, cleaned (https cover only), or empty. */
    static QVariantMap mediaFrom(const QJsonObject &details);
    /** The embed a player resolution allows in the app (Spotify, VK), or empty. */
    static QString allowedEmbed(const QJsonObject &player, QString *provider, QString *kind = nullptr);
    // The room's own clear HLS link as the server read it, or empty.
    static QString allowedStream(const QJsonObject &stream, const QString &roomUrl);
    qint64 playbackStamp() const { return m_playbackStamp; }
    bool steering() const { return m_steering; }
    QString demoStatus() const { return m_demoStatus; }
    QString demoUrl() const { return m_demoUrl; }
    QString demoUserName() const { return m_demoUserName; }
    QString demoPausedByName() const { return m_demoPausedByName; }
    QString demoUserId() const { return m_demoUser; }
    bool demoChannelOpen() const { return m_demoChannelOpen; }
    /** The signed-in account this room state belongs to (lower case). */
    QString viewerId() const { return m_viewer.toLower(); }
    /** An image as the server takes it (≤ 2 MiB, ≤ 2560 px): JPEG, or PNG with transparency. */
    static QByteArray chatImageBytes(const QImage &image, QByteArray *type);
    bool demoMine() const { return !m_demoStatus.isEmpty() && !m_viewer.isEmpty() && m_demoUser == m_viewer.toLower(); }
    /** Applies a demo record against the server's time (public for tests). */
    static QString currentDemoStatus(const QJsonObject &demo, const QDateTime &serverTime);
    /** Removes a queued link (its author or a host; the server decides). */
    Q_INVOKABLE void removeFromQueue(const QString &itemId);
    QVariantList invites() const { return m_invites; }
    QVariantMap issuedInvite() const { return m_issuedInvite; }
    bool moderating() const { return m_moderating; }
    /** Owner: issues an invitation; issuedInvite holds it once. */
    Q_INVOKABLE void issueInvite();
    Q_INVOKABLE void revokeInvite(const QString &inviteId);
    /** kick / promote / demote another member, or leave / close yourself. */
    Q_INVOKABLE void moderate(const QString &userId, const QString &operation);
    /** Accepts a pasted invitation link or token; invitationAccepted(roomId) follows. */
    Q_INVOKABLE bool redeemInvite(const QString &text);
    /** The token in an invitation link (/join#..., /invite/...) or a bare token; empty otherwise. */
    static QString inviteToken(const QString &text);
    /** Host: makes a queued link the room's source now. */
    Q_INVOKABLE void playFromQueue(const QString &itemId);
    /** Music rooms, host: mixes everyone's queued tracks, a track from each person in turn. */
    Q_INVOKABLE void mixQueue();
    /**
     * Host: publishes play/pause at a position (seconds) for the current,
     * synchronizable source. False when not allowed locally.
     */
    Q_INVOKABLE bool setPlayback(const QString &state, double position);
    QVariantMap linkCheck() const { return m_linkCheck; }
    /** Checks a link being typed into the add form (debounced); empty clears. */
    Q_INVOKABLE void checkLink(const QString &url);
    /** Reads the server's `media` answer into linkCheck's shape (public for tests). */
    static QVariantMap linkCheckFrom(const QJsonObject &media);
    /** Adds a link to the queue; false when the link is not acceptable. */
    Q_INVOKABLE bool addToQueue(const QString &url);
    /** Host: makes a link the room's source now (it passes through the queue). */
    Q_INVOKABLE bool playNow(const QString &url);

    Q_INVOKABLE void open(const QString &roomId);
    Q_INVOKABLE void close();
    Q_INVOKABLE void join();
    /** Starts sending; returns false (and keeps the text) when invalid. */
    Q_INVOKABLE bool send(const QString &text, const QString &replyTo = QString());
    bool repliesAvailable() const { return m_chat.repliesKnown(); }
    QVariantMap queueInfo() const { return m_queueInfo; }
    /** Shows a queued link's details (the same check as the add field); an empty id hides them. */
    Q_INVOKABLE void inspectQueued(const QString &itemId, const QString &url);
    QString siteUrl() const { return m_siteUrl; }
    bool siteAvailable() const { return m_siteAvailable; }
    bool siteSaving() const { return m_siteSaving; }
    /** Host: opens a website on every device (each loads it itself); "" closes it. */
    Q_INVOKABLE bool setSite(const QString &url);
    /** A sticker (hey, hype, love, laugh, cozy, wow, cry, gg). */
    Q_INVOKABLE bool sendSticker(const QString &stickerId);
    /** An image file (JPEG, PNG or WebP up to 2 MiB; larger ones are scaled down). */
    Q_INVOKABLE bool sendImageFile(const QUrl &file);
    /** An image from the clipboard (Ctrl+V); false when it holds none. */
    Q_INVOKABLE bool sendClipboardImage();
    /** The stickers the website has, in its order. */
    Q_INVOKABLE QStringList stickers() const;
    QVariantList bots() const { return m_bots; }
    Q_INVOKABLE void retry() { load(true); }
    /** Looks the current track's lyrics up again (the "find the lyrics again" tool). */
    Q_INVOKABLE void reloadLyrics()
    {
        m_lyricsFor.clear();
        requestLyrics();
    }
    int tracksVersion() const { return m_tracksVersion; }
    bool sourceIsPlaylist() const;
    /** A queue item's details: { title, author, cover, provider, duration } or empty. */
    Q_INVOKABLE QVariantMap track(const QString &itemId) const { return m_tracks.value(itemId); }
    /** Adds every track of the room's playlist source to the queue. */
    Q_INVOKABLE bool queueSourceTracks();
    QVariantMap lastImport() const { return m_lastImport; }
    QVariantList history() const { return m_history; }
    QVariantMap playlist() const { return m_playlist; }
    QVariantMap lyrics() const { return m_lyrics; }
    /** Host: the track that played before (it is queued again and played). False without one. */
    Q_INVOKABLE bool previous();
    /** Removes queued tracks that are already queued earlier (same link). */
    Q_INVOKABLE void removeDuplicates();
    /**
     * True once, right after the host chose a track here (play, next,
     * previous, the end of a track): the player then starts it for everyone.
     */
    bool takeAutoplay();
    /** The host's newest choice is shown but the server has not confirmed it yet. */
    bool sourcePending() const { return !m_optimisticUrl.isEmpty(); }
    /** What the provider's own player says about the current track (title, artist, cover, length). */
    void applyLiveMedia(const QJsonObject &meta);
    /** True for a playlist, album or set link (Spotify, YouTube, SoundCloud). */
    static bool isPlaylistLink(const QString &url);

    /**
     * Development capture only (KATSODI_CAPTURE): shows a made-up video room
     * built here, without the server (format "video" or "music"). Nothing is
     * written anywhere.
     */
    Q_INVOKABLE void captureSample(const QString &format);
    /** Applies a snapshot body (public for tests). */
    void applySnapshot(const QJsonObject &body);

signals:
    void roomChanged();
    void stateChanged();
    void sendChanged();
    /** A message was accepted by the server; the composer may clear. */
    void sent();
    /** The server refused a message: its text, to put back in the composer. */
    void sendFailed(const QString &text);
    /** A sticker or an image was accepted (the composer's text stays). */
    void mediaSent();
    void queued();
    void invitationAccepted(const QString &roomId);
    void tracksChanged();
    void lyricsChanged();
    void linkCheckChanged();
    void queueInfoChanged();

private:
    void resolveEmbed();
    void loadTracks();
    QString playing() const;
    void setOwnTrack(const QString &item, const QString &url);
    QString m_ownUrl, m_ownItem, m_ownLoadedFor;
    bool m_musicModeSaving = false;
    QHash<QString, QVariantMap> m_tracks; // queue item id -> details (empty map: none found)
    int m_tracksVersion = 0;
    bool m_tracksBusy = false;
    bool sendImageBytes(const QByteArray &data, const QByteArray &type);
    void load(bool full);
    void schedule();
    void ping();
    /** One room at a time (server 3100): shown now, or no longer shown. */
    void presence(bool present);

    ApiClient *m_api;
    Session *m_session;
    Preferences *m_preferences;
    Strings *m_strings = nullptr;
    QString botName(const QString &username, const QString &fallback) const;
    ChatModel m_chat;
    QTimer m_poll, m_occupancy;
    // Polls in a row that brought nothing new, the last answer without what
    // moves on its own, and whether a shared video plays (schedule()).
    int m_quietPolls = 0;
    QJsonObject m_lastKey;
    bool m_playing = false;
    QString m_roomId, m_errorKey, m_role, m_actionErrorKey;
    QString m_viewer; // the account the current state was loaded for
    RoomRecord m_room;
    QVariantList m_members, m_queue, m_invites, m_bots;
    QVariantMap m_issuedInvite;
    bool m_moderating = false;
    void roomAction(const QString &path, const QJsonObject &body, bool remove);
    QString m_playback;
    double m_playbackPosition = 0;
    bool m_queueing = false, m_steering = false;
    qint64 m_playbackStamp = 0;
    QString m_demoStatus, m_demoUrl, m_demoUser, m_demoUserName, m_demoPausedByName;
    bool m_demoChannelOpen = false;
    QHash<QString, QString> m_usernames; // profile id -> username
    void queueAction(const QString &path, bool remove);
    QString m_embedUrl, m_embedProvider, m_embedFor; // m_embedFor: the source it was resolved for
    QString m_embedKind = QStringLiteral("embed");
    QVariantMap m_media;
    QVariantMap m_linkCheck;
    QVariantMap m_queueInfo;
    quint64 m_queueInfoGeneration = 0;
    QString m_siteUrl;
    bool m_siteAvailable = false, m_siteSaving = false;
    QTimer m_linkDelay;
    QString m_linkPending;
    quint64 m_linkGeneration = 0;
    void sendLinkCheck();
    QString m_playNow; // a link queued by playNow, played once it is in the queue
    bool m_playFirst = false; // after loading a playlist: the host starts its first track
    // A track the host just chose, shown and loaded at once while the server
    // catches up (snapshots in between keep it).
    QString m_optimisticUrl, m_optimisticItem;
    QElapsedTimer m_optimisticAge, m_autoplayAge;
    QVariantList m_history;
    QVariantMap m_playlist, m_lyrics;
    QString m_lyricsFor; // the track the lyrics are for (title, artist, length)
    QTimer m_lyricsDelay;
    void requestLyrics();
    /** LRCLIB asked directly (when the server found nothing or failed). */
    void requestLyricsDirect(const QString &key, const QString &title, const QString &artist, double length);
    void setLyrics(const QString &key, const QVariantList &synced, const QString &plain, bool instrumental);
    QNetworkAccessManager *m_lyricsNet = nullptr;
public:
    /** "[01:02.34] words" lines into [{ time, text }] in time order (public for tests). */
    static QVariantList parseLrc(const QString &lrc);
    /** The words a lyrics search matches on: no "(from …)", "(feat. …)", "[…]" (public for tests). */
    static QString lyricsSearchTitle(const QString &title);
private:
    bool m_goingBack = false; // previous(): the track left is not remembered (back walks back)
    QSet<QString> m_importedSources; // playlists loaded in this session (not loaded twice)
    void rememberSource(const QString &previousUrl, const QVariantMap &previousMedia);
    QVariantMap m_lastImport;
    bool m_loading = false, m_joined = false, m_sending = false, m_joining = false, m_inFlight = false;
    int m_textsInFlight = 0;
    quint64 m_pendingSerial = 0;
    quint64 m_generation = 0;
};

} // namespace katsodi
