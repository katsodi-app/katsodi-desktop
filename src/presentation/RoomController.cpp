#include "presentation/RoomController.h"
#include <QImage>
#include <QGuiApplication>
#include <QFileInfo>
#include <QFile>
#include <QClipboard>
#include <QBuffer>

#include "application/Session.h"
#include "presentation/Strings.h"
#include "domain/Text.h"
#include "infrastructure/api/ApiClient.h"
#include "presentation/Preferences.h"

#include <QJsonArray>
#include <algorithm>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>

namespace katsodi {

RoomController::RoomController(ApiClient *api, Session *session, Preferences *preferences, QObject *parent)
    : QObject(parent), m_api(api), m_session(session), m_preferences(preferences)
{
    m_poll.setSingleShot(true);
    connect(&m_poll, &QTimer::timeout, this, [this] { load(false); });
    // The website pings every 30 s while a member has the room open.
    m_occupancy.setInterval(30000);
    m_lyricsDelay.setSingleShot(true);
    m_lyricsDelay.setInterval(600);
    connect(&m_lyricsDelay, &QTimer::timeout, this, &RoomController::requestLyrics);
    connect(this, &RoomController::stateChanged, this, [this] {
        const QString key = m_media.value(QStringLiteral("title")).toString() + u'|'
                            + m_media.value(QStringLiteral("author")).toString();
        if (m_room.format == QLatin1StringView("music") && key != m_lyricsFor)
            m_lyricsDelay.start();
    });
    connect(&m_occupancy, &QTimer::timeout, this, &RoomController::ping);
    m_linkDelay.setSingleShot(true);
    m_linkDelay.setInterval(400);
    connect(&m_linkDelay, &QTimer::timeout, this, &RoomController::sendLinkCheck);
    // A different account must not keep the previous account's room state.
    connect(session, &Session::changed, this, [this] {
        if (!m_roomId.isEmpty() && m_session->userId() != m_viewer)
            open(m_roomId);
    });
}

void RoomController::open(const QString &roomId)
{
    close();
    if (!isUuid(roomId)) {
        m_errorKey = QStringLiteral("roomNotFound");
        emit stateChanged();
        return;
    }
    m_roomId = roomId.toLower();
    m_playlist = m_preferences->roomPlaylist(m_roomId);
    m_viewer = m_session->userId();
    m_chat.setViewer(m_viewer);
    emit roomChanged();
    load(true);
}

void RoomController::captureSample(const QString &format)
{
    if (qEnvironmentVariableIsEmpty("KATSODI_CAPTURE"))
        return;
    close();
    const QString room = QStringLiteral("90000000-0000-4000-8000-000000000001");
    const QString me = m_session->userId().isEmpty() ? QStringLiteral("90000000-0000-4000-8000-0000000000a1") : m_session->userId();
    const QStringList others{QStringLiteral("90000000-0000-4000-8000-0000000000b2"), QStringLiteral("90000000-0000-4000-8000-0000000000c3"),
                             QStringLiteral("90000000-0000-4000-8000-0000000000d4")};
    const QStringList names{QStringLiteral("Mira"), QStringLiteral("kenji_fox"), QStringLiteral("Lev")};
    m_roomId = room;
    m_viewer = me;
    m_chat.setViewer(m_viewer);
    emit roomChanged();
    QJsonArray members{QJsonObject{{"user_id", me}, {"role", "owner"}, {"status", "active"}}};
    QJsonArray profiles{QJsonObject{{"id", me}, {"display_name", m_session->displayName().isEmpty() ? QStringLiteral("You") : m_session->displayName()},
                                    {"username", QStringLiteral("you")}}};
    for (int i = 0; i < others.size(); ++i) {
        members.append(QJsonObject{{"user_id", others[i]}, {"role", "member"}, {"status", "active"}});
        profiles.append(QJsonObject{{"id", others[i]}, {"display_name", names[i]}, {"username", names[i].toLower()}});
    }
    const QStringList lines{QStringLiteral("кто с попкорном?"), QStringLiteral("начинаем через минуту"),
                            QStringLiteral("звук нормальный у всех?"), QStringLiteral("да, всё ок"),
                            QStringLiteral("этот момент 🔥"), QStringLiteral("перемотай на 2:10 пожалуйста")};
    QJsonArray messages;
    for (int i = 0; i < lines.size(); ++i)
        messages.append(QJsonObject{{"id", QStringLiteral("90000000-0000-4000-8000-%1").arg(100 + i, 12, 10, QLatin1Char('0'))},
                                    {"sender_id", i % 4 == 3 ? me : others[i % 3]}, {"body", lines[i]}, {"kind", "text"},
                                    // "да, всё ок" answers the sound question (replies are shown).
                                    {"reply_to", i == 3 ? QJsonValue(QStringLiteral("90000000-0000-4000-8000-000000000102")) : QJsonValue()},
                                    {"created_at", QDateTime::currentDateTimeUtc().addSecs(-600 + i * 60).toString(Qt::ISODateWithMs)}});
    // A room bot answering, its answer behind a spoiler (fandom rooms).
    const QString bot = QStringLiteral("90000000-0000-4000-8000-0000000000e5");
    profiles.append(QJsonObject{{"id", bot}, {"display_name", "Голокрон"}, {"username", "holocron"}, {"is_bot", true}});
    messages.append(QJsonObject{{"id", "90000000-0000-4000-8000-000000000190"}, {"sender_id", others[0]}, {"body", "а кто отец Люка?"},
                                {"kind", "text"}, {"created_at", QDateTime::currentDateTimeUtc().addSecs(-30).toString(Qt::ISODateWithMs)}});
    messages.append(QJsonObject{{"id", "90000000-0000-4000-8000-000000000191"}, {"sender_id", bot},
                                {"body", "⚠️ Спойлер! ||Отец Люка — Энакин Скайуокер, ставший Дартом Вейдером.||"}, {"kind", "text"},
                                {"reply_to", "90000000-0000-4000-8000-000000000190"},
                                {"created_at", QDateTime::currentDateTimeUtc().addSecs(-29).toString(Qt::ISODateWithMs)}});
    const QJsonArray bots{QJsonObject{{"id", bot}, {"username", "holocron"}, {"display_name", "Голокрон"}, {"role", "fandom"}},
                          QJsonObject{{"id", "90000000-0000-4000-8000-0000000000f6"}, {"username", "tyoplyj_pled"}, {"display_name", "Тёплый плед"}, {"role", "guest"}}};
    const bool music = format == QLatin1StringView("music");
    QJsonArray queue;
    const QStringList links = music ? QStringList{QStringLiteral("https://soundcloud.com/a/one"), QStringLiteral("https://soundcloud.com/b/two"),
                                                  QStringLiteral("https://soundcloud.com/a/three"), QStringLiteral("https://soundcloud.com/b/four"),
                                                  QStringLiteral("https://soundcloud.com/a/five")}
                                    : QStringList{QStringLiteral("https://vimeo.com/76979871"), QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ")};
    for (int i = 0; i < links.size(); ++i)
        queue.append(QJsonObject{{"id", QStringLiteral("90000000-0000-4000-8000-%1").arg(200 + i, 12, 10, QLatin1Char('0'))},
                                 {"url", links[i]}, {"added_by", music ? others[i % 2] : others[i % 3]}, {"created_at", "2026-11-21T10:00:00Z"}});
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    applySnapshot(QJsonObject{
        {"room", QJsonObject{{"id", room}, {"owner_id", me}, {"name", music ? QStringLiteral("Lo-fi вечер") : QStringLiteral("Кино по пятницам")},
                             {"description", QStringLiteral("Смотрим вместе каждую пятницу")}, {"format", music ? "music" : "video"},
                             {"visibility", "public"}, {"url", "https://www.youtube.com/watch?v=aqz-KE-bpKQ"}, {"art", "orbit"},
                             {"closed_at", QJsonValue::Null}, {"created_at", "2026-11-20T10:00:00.000+00:00"}, {"fandom_id", QJsonValue::Null}}},
        {"joined", true}, {"members", members}, {"profiles", profiles}, {"messages", messages}, {"queue", queue}, {"bots", bots},
        {"site", QJsonValue()},
        // "demo-phone" / "demo-monitor": someone is showing a screen (ScreenController.captureSample).
        {"demo", format.startsWith(QLatin1StringView("demo"))
                     ? QJsonValue(QJsonObject{{"status", "live"}, {"user_id", others[0]}, {"seen_at", now}, {"url", QJsonValue()}})
                     : QJsonValue()},
        {"playback", QJsonObject{{"state", "paused"}, {"position", 42.0}, {"updated_at", now},
                                 {"source_url", "https://www.youtube.com/watch?v=aqz-KE-bpKQ"}}},
        {"serverTime", now}});
    if (music) {
        // What the server would have told about the tracks (there is no server here).
        const QString cover = QStringLiteral("https://i1.sndcdn.com/artworks-zzFl8vqxgsAtCI5y-oyvRJA-t500x500.jpg");
        m_embedFor = m_room.url;
        m_media = {{QStringLiteral("title"), QStringLiteral("Go Easy")}, {QStringLiteral("author"), QStringLiteral("Dua Lipa")},
                   {QStringLiteral("duration"), 192.0},
                   {QStringLiteral("provider"), QStringLiteral("SoundCloud")}, {QStringLiteral("cover"), cover}};
        const QStringList titles{QStringLiteral("Overtown Lights"), QStringLiteral("Macacoa 2000"), QStringLiteral("Suzuki"),
                                 QStringLiteral("Go Easy"), QStringLiteral("Starting From Zero")};
        const QStringList artists{QStringLiteral("Atlantic Records"), QStringLiteral("Fuerza Regida"), QStringLiteral("Fuerza Regida"),
                                  QStringLiteral("Dua Lipa"), QStringLiteral("Justice, Michael McDonald")};
        for (int i = 0; i < m_queue.size(); ++i)
            m_tracks.insert(m_queue[i].toMap().value(QStringLiteral("id")).toString(),
                            {{QStringLiteral("title"), titles.value(i)}, {QStringLiteral("author"), artists.value(i)},
                             {QStringLiteral("cover"), cover}, {QStringLiteral("duration"), 150.0 + i * 23}});
        m_tracksBusy = true; // nothing to fetch for a made-up room
        ++m_tracksVersion;
        emit tracksChanged();
        emit stateChanged();
    }
}

void RoomController::close()
{
    ++m_generation; // drops every answer still on its way
    ++m_linkGeneration;
    m_linkDelay.stop();
    m_linkPending.clear();
    if (!m_linkCheck.isEmpty()) {
        m_linkCheck.clear();
        emit linkCheckChanged();
    }
    ++m_queueInfoGeneration;
    if (!m_queueInfo.isEmpty()) {
        m_queueInfo.clear();
        emit queueInfoChanged();
    }
    m_siteUrl.clear();
    m_siteAvailable = false;
    m_siteSaving = false;
    m_poll.stop();
    if (m_occupancy.isActive())
        presence(false); // off this room's people list at once
    m_occupancy.stop();
    m_inFlight = false;
    m_roomId.clear();
    m_room = RoomRecord{};
    m_members.clear();
    m_bots.clear();
    m_queue.clear();
    m_playlist.clear();
    m_lyrics.clear();
    m_lyricsFor.clear();
    m_history.clear();
    m_importedSources.clear();
    m_optimisticUrl.clear();
    m_optimisticItem.clear();
    m_ownUrl.clear();
    m_ownItem.clear();
    m_ownLoadedFor.clear();
    m_musicModeSaving = false;
    m_tracks.clear();
    m_tracksBusy = false;
    ++m_tracksVersion;
    emit tracksChanged();
    m_invites.clear();
    m_issuedInvite.clear();
    m_moderating = false;
    m_playback.clear();
    m_demoStatus.clear();
    m_demoUrl.clear();
    m_demoUser.clear();
    m_playbackPosition = 0;
    m_queueing = false;
    m_joined = false;
    m_loading = false;
    m_sending = false;
    m_joining = false;
    m_errorKey.clear();
    m_actionErrorKey.clear();
    m_role.clear();
    m_chat.clear();
    emit roomChanged();
    emit stateChanged();
    emit sendChanged();
}

void RoomController::load(bool full)
{
    if (m_roomId.isEmpty() || m_inFlight)
        return;
    m_poll.stop();
    m_inFlight = true;
    if (full) {
        m_loading = m_room.id.isEmpty();
        emit stateChanged();
    }
    QString path = QStringLiteral("/api/native/v1/rooms/") + m_roomId;
    const QString after = m_chat.lastId();
    if (!full && !after.isEmpty())
        path += QStringLiteral("?after=") + after;
    const quint64 generation = m_generation;
    m_api->get(path, this, [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_inFlight = false;
        m_loading = false;
        if (error) {
            if (error->code == QLatin1StringView("not_found")) {
                // Missing, hidden and lost access look the same on purpose.
                m_room = RoomRecord{};
                m_joined = false;
                m_members.clear();
                m_bots.clear();
                m_invites.clear();
                m_chat.clear();
                m_occupancy.stop();
                m_errorKey = QStringLiteral("roomNotFound");
                emit stateChanged();
                return; // no more polling for a room we cannot see
            }
            m_errorKey = error->messageKey;
            emit stateChanged();
            schedule();
            return;
        }
        // A quiet poll: nothing changed but the server time, a playing position
        // extrapolated to it, and the occupancy time the pings refresh.
        QJsonObject key = body;
        key.remove(QLatin1StringView("serverTime"));
        QJsonObject room = key.value(QLatin1StringView("room")).toObject();
        room.remove(QLatin1StringView("last_occupied_at"));
        room.remove(QLatin1StringView("inactive_at"));
        key.insert(QLatin1StringView("room"), room);
        QJsonObject playback = key.value(QLatin1StringView("playback")).toObject();
        m_playing = playback.value(QLatin1StringView("state")).toString() == QLatin1StringView("playing");
        if (!playback.isEmpty()) {
            playback.remove(QLatin1StringView("position"));
            key.insert(QLatin1StringView("playback"), playback);
        }
        m_quietPolls = key == m_lastKey ? m_quietPolls + 1 : 0;
        m_lastKey = key;
        applySnapshot(body);
        schedule();
    });
}

void RoomController::applySnapshot(const QJsonObject &body)
{
    auto room = parseRoom(body.value(QLatin1StringView("room")).toObject());
    if (!room) {
        m_errorKey = QStringLiteral("errorServer");
        emit stateChanged();
        return;
    }
    if (!m_roomId.isEmpty() && room->id != m_roomId)
        return; // an answer for another room is never shown here
    const QString previousUrl = m_room.url;
    const QVariantMap previousMedia = m_media;
    m_room = *room;
    if (ownMusic()) {
        // Everyone their own: the shared track is not followed here; this
        // device's track (remembered per room) plays instead.
        m_optimisticUrl.clear();
        m_optimisticItem.clear();
        if (m_ownLoadedFor != m_roomId) {
            m_ownLoadedFor = m_roomId;
            const QVariantMap saved = m_preferences->ownTrack(m_roomId);
            const QString url = saved.value(QStringLiteral("url")).toString();
            const QString item = saved.value(QStringLiteral("item")).toString();
            m_ownUrl = isAcceptableSource(url) && url.size() <= 2048 ? url : QString();
            m_ownItem = !m_ownUrl.isEmpty() && isUuid(item) ? item.toLower() : QString();
        }
    } else if (!m_optimisticUrl.isEmpty()) {
        if (m_room.url == m_optimisticUrl || m_optimisticAge.elapsed() > 8000) {
            m_optimisticUrl.clear();
            m_optimisticItem.clear();
        } else {
            m_room.url = m_optimisticUrl;
        }
    }
    // Someone else changed the track: what played goes into history.
    if (!ownMusic() && m_optimisticUrl.isEmpty() && m_room.url != previousUrl)
        rememberSource(previousUrl, previousMedia);
    m_errorKey = room->closed ? QStringLiteral("roomClosed") : QString();
    m_joined = body.value(QLatin1StringView("joined")).toBool(false);
    resolveEmbed();

    QHash<QString, QString> names;
    QSet<QString> botIds;
    QHash<QString, QString> avatars; // id -> picture version (people with a picture)
    m_usernames.clear();
    for (const QJsonValue &item : body.value(QLatin1StringView("profiles")).toArray())
        if (auto profile = parseProfile(item.toObject())) {
            names.insert(profile->id, profile->bot ? botName(profile->username, profile->displayName) : profile->displayName);
            m_usernames.insert(profile->id, profile->username);
            if (profile->hasAvatar)
                avatars.insert(profile->id, profile->mediaVersion);
            if (profile->bot)
                botIds.insert(profile->id);
        }
    // The room's bots now (its fandom bot and visiting guests): listed apart
    // from people, always marked as bots.
    m_bots.clear();
    for (const QJsonValue &item : body.value(QLatin1StringView("bots")).toArray()) {
        const QJsonObject bot = item.toObject();
        const QString id = bot.value(QLatin1StringView("id")).toString().toLower();
        const QString name = botName(bot.value(QLatin1StringView("username")).toString().left(40),
                                     bot.value(QLatin1StringView("display_name")).toString().left(60));
        if (!isUuid(id) || name.isEmpty())
            continue;
        names.insert(id, name);
        m_usernames.insert(id, bot.value(QLatin1StringView("username")).toString().left(40));
        botIds.insert(id);
        m_bots.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), name},
                                  {QStringLiteral("username"), m_usernames.value(id)},
                                  {QStringLiteral("initials"), initials(name)},
                                  {QStringLiteral("fandom"), bot.value(QLatin1StringView("role")).toString() == QLatin1StringView("fandom")}});
        if (m_bots.size() >= 20)
            break;
    }
    m_chat.setNames(names);
    m_chat.setBots(botIds);
    m_chat.setAvatars(avatars);
    // "Open on each device" (the website's room site): only the link is shared.
    m_siteAvailable = body.contains(QLatin1StringView("site"));
    const QString site = body.value(QLatin1StringView("site")).toObject().value(QLatin1StringView("url")).toString();
    m_siteUrl = isAcceptableSource(site) && site.startsWith(QLatin1StringView("https://")) ? site.left(2048) : QString();

    m_members.clear();
    m_role.clear();
    for (const QJsonValue &item : body.value(QLatin1StringView("members")).toArray()) {
        auto member = parseMember(item.toObject());
        if (!member)
            continue;
        if (member->userId == m_viewer)
            m_role = member->role;
        m_members.append(QVariantMap{{QStringLiteral("id"), member->userId},
                                     {QStringLiteral("name"), names.value(member->userId, QStringLiteral("Katsodi"))},
                                     {QStringLiteral("role"), member->role},
                                     {QStringLiteral("initials"), initials(names.value(member->userId))},
                                     {QStringLiteral("username"), m_usernames.value(member->userId)},
                                     {QStringLiteral("hasAvatar"), avatars.contains(member->userId)},
                                     {QStringLiteral("avatarVersion"), avatars.value(member->userId)},
                                     {QStringLiteral("bot"), botIds.contains(member->userId)}});
        if (m_members.size() >= 200)
            break;
    }
    // What the viewer may do to each member (the website's rules; the
    // database decides in the end).
    const bool owner = m_role == QLatin1StringView("owner"), moderator = m_role == QLatin1StringView("moderator");
    for (QVariant &entry : m_members) {
        QVariantMap member = entry.toMap();
        const QString role = member.value(QStringLiteral("role")).toString();
        const bool self = !m_viewer.isEmpty() && member.value(QStringLiteral("id")).toString() == m_viewer.toLower();
        member.insert(QStringLiteral("self"), self);
        member.insert(QStringLiteral("canPromote"), owner && role != QLatin1StringView("owner"));
        member.insert(QStringLiteral("canKick"), !self && role != QLatin1StringView("owner")
                                                    && (owner || (moderator && role == QLatin1StringView("member"))));
        entry = member;
    }

    // Live invitations; the server sends them to the owner only.
    m_invites.clear();
    for (const QJsonValue &item : body.value(QLatin1StringView("invites")).toArray()) {
        const QJsonObject invite = item.toObject();
        const QString id = invite.value(QLatin1StringView("id")).toString();
        if (!isUuid(id) || !invite.value(QLatin1StringView("revoked_at")).isNull())
            continue;
        m_invites.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("expires"),
             QDateTime::fromString(invite.value(QLatin1StringView("expires_at")).toString(), Qt::ISODateWithMs)},
            {QStringLiteral("uses"), invite.value(QLatin1StringView("uses")).toInt()},
            {QStringLiteral("maxUses"), invite.value(QLatin1StringView("max_uses")).toInt()}});
        if (m_invites.size() >= 20)
            break;
    }

    // Queue (links waiting to play) and the shared timeline, when present.
    m_queue.clear();
    for (const QJsonValue &item : body.value(QLatin1StringView("queue")).toArray()) {
        const QJsonObject entry = item.toObject();
        const QString id = entry.value(QLatin1StringView("id")).toString();
        const QString url = entry.value(QLatin1StringView("url")).toString();
        if (!isUuid(id) || url.isEmpty() || url.size() > 2048 || id == m_optimisticItem)
            continue;
        const QString addedBy = entry.value(QLatin1StringView("added_by")).toString();
        m_queue.append(QVariantMap{{QStringLiteral("id"), id},
                                   {QStringLiteral("url"), url},
                                   {QStringLiteral("host"), QUrl(url).host()},
                                   {QStringLiteral("addedBy"), names.value(addedBy.toLower())},
                                   {QStringLiteral("addedById"), addedBy.toLower()},
                                   {QStringLiteral("mine"), !m_viewer.isEmpty() && addedBy.toLower() == m_viewer.toLower()}});
        if (m_queue.size() >= 300)
            break;
    }
    if (m_room.format == QLatin1StringView("music"))
        loadTracks();
    if (m_playFirst && !m_queue.isEmpty()) {
        m_playFirst = false;
        const QString first = m_queue.first().toMap().value(QStringLiteral("id")).toString();
        if (canControl() && !ownMusic() && syncKind().isEmpty())
            QTimer::singleShot(0, this, [this, first] { playFromQueue(first); });
    }
    if (!m_playNow.isEmpty()) {
        const QString wanted = std::exchange(m_playNow, QString());
        // The server may tidy the link; then it is the newest item.
        QString id;
        for (qsizetype i = m_queue.size() - 1; i >= 0 && id.isEmpty(); --i)
            if (m_queue[i].toMap().value(QStringLiteral("url")).toString() == wanted)
                id = m_queue[i].toMap().value(QStringLiteral("id")).toString();
        if (id.isEmpty() && !m_queue.isEmpty())
            id = m_queue.last().toMap().value(QStringLiteral("id")).toString();
        if (!id.isEmpty())
            QTimer::singleShot(0, this, [this, id] { playFromQueue(id); });
    }
    const QJsonObject playback = body.value(QLatin1StringView("playback")).toObject();
    const QString state = playback.value(QLatin1StringView("state")).toString();
    m_playback = state == QLatin1StringView("playing") || state == QLatin1StringView("paused") ? state : QString();
    m_playbackPosition = 0;
    m_playbackStamp = 0;
    if (!m_playback.isEmpty()) {
        const double position = playback.value(QLatin1StringView("position")).toDouble();
        const auto updated = parseTimestamp(playback.value(QLatin1StringView("updated_at")).toString());
        // The server already extrapolated a playing position to its response time
        // (get_room_playback); adding the time since updated_at again put members
        // ahead by the time since the host's last action.
        if (std::isfinite(position) && position >= 0 && position <= 172800)
            m_playbackPosition = position;
        // Changes are told apart by the server's own timestamp.
        if (updated)
            m_playbackStamp = updated->toMSecsSinceEpoch();
        // A timeline of an earlier source does not apply to the current one.
        if (playback.value(QLatin1StringView("source_url")).toString() != m_room.url) {
            m_playback.clear();
            m_playbackPosition = 0;
            m_playbackStamp = 0;
        }
    }

    if (ownMusic()) {
        // Nothing of the room's timeline applies to a device playing for itself.
        m_playback.clear();
        m_playbackPosition = 0;
        m_playbackStamp = 0;
    }

    // The link demo, when current (same rule as demoCurrent on the website).
    const QJsonObject demo = body.value(QLatin1StringView("demo")).toObject();
    const auto serverNow = parseTimestamp(body.value(QLatin1StringView("serverTime")).toString());
    m_demoStatus = serverNow ? currentDemoStatus(demo, *serverNow) : QString();
    m_demoUser = m_demoStatus.isEmpty() ? QString() : demo.value(QLatin1StringView("user_id")).toString().toLower();
    const QString demoUrl = demo.value(QLatin1StringView("url")).toString();
    m_demoUrl = !m_demoStatus.isEmpty() && isAcceptableSource(demoUrl) ? demoUrl : QString();
    m_demoUserName = names.value(m_demoUser, QStringLiteral("Katsodi"));
    m_demoPausedByName = names.value(demo.value(QLatin1StringView("paused_by")).toString().toLower());
    m_demoChannelOpen = !m_demoStatus.isEmpty() && demo.value(QLatin1StringView("annotations_open")).toBool();

    std::vector<MessageRecord> messages;
    for (const QJsonValue &item : body.value(QLatin1StringView("messages")).toArray())
        if (auto message = parseMessage(item.toObject()))
            messages.push_back(std::move(*message));
    if (body.contains(QLatin1StringView("messageIds"))) {
        QStringList ids;
        for (const QJsonValue &id : body.value(QLatin1StringView("messageIds")).toArray())
            if (isUuid(id.toString()))
                ids.append(id.toString().toLower());
        m_chat.applyDelta(ids, std::move(messages));
    } else {
        m_chat.replaceAll(std::move(messages));
    }

    if (m_joined && !m_room.closed && !m_occupancy.isActive()) {
        presence(true); // here now, and out of any other room's list
        ping();
        m_occupancy.start();
    } else if (!m_joined || m_room.closed) {
        m_occupancy.stop();
    }
    emit stateChanged();
}

void RoomController::schedule()
{
    if (m_roomId.isEmpty() || m_room.closed)
        return;
    // The website's rule (room-sync.ts): every 3 s while something happens or
    // a shared video plays (a host's pause must arrive quickly), 6 s and then
    // 10 s while the room stays quiet; doubled in low-resource mode.
    int delay = 3000;
    if (!m_playing && m_quietPolls >= 15)
        delay = 10000;
    else if (!m_playing && m_quietPolls >= 5)
        delay = 6000;
    m_poll.start(m_preferences->lowResources() ? delay * 2 : delay);
}

void RoomController::ping()
{
    if (m_roomId.isEmpty() || !m_joined)
        return;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/occupancy").arg(m_roomId), {}, this,
                [](const QJsonObject &, const ApiError *) {});
}

void RoomController::presence(bool present)
{
    if (m_roomId.isEmpty())
        return;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/presence").arg(m_roomId),
                QJsonObject{{QStringLiteral("present"), present}}, this,
                [](const QJsonObject &, const ApiError *) {});
}

void RoomController::join()
{
    if (m_roomId.isEmpty() || m_joining || m_joined)
        return;
    m_joining = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/join").arg(m_roomId), {}, this,
                [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_joining = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        emit sendChanged();
        load(true);
    });
}

QString RoomController::currentDemoStatus(const QJsonObject &demo, const QDateTime &serverTime)
{
    const QString status = demo.value(QLatin1StringView("status")).toString();
    if (!isUuid(demo.value(QLatin1StringView("user_id")).toString()))
        return {};
    if (status == QLatin1StringView("pending")) {
        const auto requested = parseTimestamp(demo.value(QLatin1StringView("requested_at")).toString());
        return requested && requested->msecsTo(serverTime) < 10 * 60000 ? status : QString();
    }
    if (status == QLatin1StringView("live") || status == QLatin1StringView("paused")) {
        const auto seen = parseTimestamp(demo.value(QLatin1StringView("seen_at")).toString());
        return seen && seen->msecsTo(serverTime) < 60000 ? status : QString();
    }
    return {};
}

bool RoomController::canControl() const
{
    return m_joined && !m_room.closed
           && (m_role == QLatin1StringView("owner") || m_role == QLatin1StringView("moderator"));
}

QString RoomController::syncKind() const { return syncSource(playing()); }

bool RoomController::ownMusic() const
{
    return m_room.format == QLatin1StringView("music") && m_room.musicMode == QLatin1StringView("own");
}

QString RoomController::playing() const { return ownMusic() ? m_ownUrl : m_room.url; }

bool RoomController::playerControl() const
{
    return canControl() || (ownMusic() && m_joined && !m_room.closed);
}

QString RoomController::ownItem() const
{
    if (!ownMusic() || m_ownItem.isEmpty())
        return {};
    for (const QVariant &value : m_queue)
        if (value.toMap().value(QStringLiteral("id")).toString() == m_ownItem)
            return m_ownItem;
    return {};
}

QVariantMap RoomController::nextOwnTrack(const QVariantList &queue, const QString &item, bool wrap)
{
    if (queue.isEmpty())
        return {};
    qsizetype at = -1;
    for (qsizetype i = 0; i < queue.size() && !item.isEmpty(); ++i)
        if (queue[i].toMap().value(QStringLiteral("id")).toString() == item)
            at = i;
    if (at == queue.size() - 1 && !wrap)
        return {};
    const QVariantMap next = queue[(at + 1) % queue.size()].toMap();
    return {{QStringLiteral("id"), next.value(QStringLiteral("id"))}, {QStringLiteral("url"), next.value(QStringLiteral("url"))}};
}

void RoomController::setOwnTrack(const QString &item, const QString &url)
{
    m_ownItem = item;
    m_ownUrl = url;
    m_ownLoadedFor = m_roomId;
    m_preferences->setOwnTrack(m_roomId, url.isEmpty() ? QVariantMap{}
                                                       : QVariantMap{{QStringLiteral("item"), item}, {QStringLiteral("url"), url}});
    // Picked here: it starts by itself once its player is ready.
    if (!url.isEmpty())
        m_autoplayAge.start();
    resolveEmbed();
    // What is known about the track already (its row's details).
    if (m_media.isEmpty() && !item.isEmpty())
        m_media = m_tracks.value(item);
    emit stateChanged();
}

void RoomController::playOwn(const QString &itemId)
{
    if (!ownMusic() || !m_joined || m_room.closed || !isUuid(itemId))
        return;
    for (const QVariant &value : m_queue) {
        const QVariantMap item = value.toMap();
        if (item.value(QStringLiteral("id")).toString() == itemId) {
            setOwnTrack(itemId, item.value(QStringLiteral("url")).toString());
            return;
        }
    }
}

void RoomController::ownEnded()
{
    if (!ownMusic() || m_queue.isEmpty())
        return;
    const QVariantMap next = nextOwnTrack(m_queue, m_ownItem, false);
    setOwnTrack(next.value(QStringLiteral("id")).toString(), next.value(QStringLiteral("url")).toString());
}

void RoomController::playItem(const QString &itemId)
{
    if (ownMusic())
        playOwn(itemId);
    else
        playFromQueue(itemId);
}

void RoomController::playNext()
{
    if (m_queue.isEmpty())
        return;
    if (ownMusic()) {
        if (!m_joined || m_room.closed)
            return;
        const QVariantMap next = nextOwnTrack(m_queue, m_ownItem, true);
        setOwnTrack(next.value(QStringLiteral("id")).toString(), next.value(QStringLiteral("url")).toString());
    } else {
        playFromQueue(m_queue.first().toMap().value(QStringLiteral("id")).toString());
    }
}

void RoomController::setMusicMode(const QString &mode)
{
    if (!canControl() || m_room.format != QLatin1StringView("music") || m_musicModeSaving || mode == m_room.musicMode
        || (mode != QLatin1StringView("synced") && mode != QLatin1StringView("own")))
        return;
    m_musicModeSaving = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/music-mode").arg(m_roomId), QJsonObject{{QStringLiteral("mode"), mode}},
                this, [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_musicModeSaving = false;
        // Before migration 3400 the server answers "unavailable".
        m_actionErrorKey = !error ? QString()
                           : error->code == QLatin1StringView("unavailable") ? QStringLiteral("musicModeUnavailable")
                                                                             : error->messageKey;
        emit sendChanged();
        load(true);
    });
}

bool RoomController::canAddQueue() const
{
    return m_joined && !m_room.closed
           && (canControl() || m_room.format != QLatin1StringView("music") || m_room.membersQueue);
}

void RoomController::setMembersQueue(bool open)
{
    if (!canControl() || m_room.format != QLatin1StringView("music") || m_musicModeSaving || open == m_room.membersQueue)
        return;
    // One music setting saves at a time (musicModeSaving covers both).
    m_musicModeSaving = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/members-queue").arg(m_roomId), QJsonObject{{QStringLiteral("open"), open}},
                this, [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_musicModeSaving = false;
        // Before migration 3500 the server answers "unavailable".
        m_actionErrorKey = !error ? QString()
                           : error->code == QLatin1StringView("unavailable") ? QStringLiteral("membersQueueUnavailable")
                                                                             : error->messageKey;
        emit sendChanged();
        load(true);
    });
}

void RoomController::queueAction(const QString &path, bool remove)
{
    if (m_roomId.isEmpty() || m_queueing || !m_joined)
        return;
    m_queueing = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    auto done = [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_queueing = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        if (error) {
            // The server refused the choice: back to what it has.
            m_optimisticUrl.clear();
            m_optimisticItem.clear();
            m_autoplayAge.invalidate();
        }
        emit sendChanged();
        load(true);
    };
    if (remove)
        m_api->del(path, this, done);
    else
        m_api->post(path, {}, this, done);
}

void RoomController::roomAction(const QString &path, const QJsonObject &body, bool remove)
{
    m_moderating = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    auto done = [this, generation](const QJsonObject &answer, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_moderating = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        const QJsonObject invite = answer.value(QLatin1StringView("invite")).toObject();
        if (!error && isUuid(invite.value(QLatin1StringView("id")).toString())) {
            const QString link = invite.value(QLatin1StringView("link")).toString();
            const QUrl url(link);
            const bool web = url.isValid()
                             && (url.scheme() == QLatin1StringView("https") || url.scheme() == QLatin1StringView("http"));
            m_issuedInvite = {{QStringLiteral("id"), invite.value(QLatin1StringView("id")).toString()},
                              {QStringLiteral("token"), inviteToken(invite.value(QLatin1StringView("token")).toString())},
                              {QStringLiteral("link"), web ? link : QString()}};
        }
        emit sendChanged();
        load(true);
    };
    if (remove)
        m_api->del(path, this, done);
    else
        m_api->post(path, body, this, done);
}

void RoomController::issueInvite()
{
    if (m_moderating || m_role != QLatin1StringView("owner") || m_room.closed)
        return;
    m_issuedInvite.clear();
    roomAction(QStringLiteral("/api/native/v1/rooms/%1/invites").arg(m_roomId), {}, false);
}

void RoomController::revokeInvite(const QString &inviteId)
{
    if (m_moderating || !isUuid(inviteId))
        return;
    if (m_issuedInvite.value(QStringLiteral("id")).toString() == inviteId)
        m_issuedInvite.clear();
    roomAction(QStringLiteral("/api/native/v1/rooms/%1/invites/%2").arg(m_roomId, inviteId), {}, true);
}

void RoomController::moderate(const QString &userId, const QString &operation)
{
    static const QStringList operations{QStringLiteral("kick"), QStringLiteral("promote"), QStringLiteral("demote"),
                                        QStringLiteral("leave"), QStringLiteral("close")};
    if (m_moderating || !isUuid(userId) || !operations.contains(operation))
        return;
    roomAction(QStringLiteral("/api/native/v1/rooms/%1/members/%2").arg(m_roomId, userId.toLower()),
               {{QStringLiteral("operation"), operation}}, false);
}

QString RoomController::inviteToken(const QString &text)
{
    static const QRegularExpression token(QStringLiteral("^[A-Za-z0-9_-]{43}$"));
    QString candidate = text.trimmed();
    if (candidate.size() > 2048)
        return {};
    const qsizetype hash = candidate.lastIndexOf(QLatin1Char('#'));
    if (hash >= 0)
        candidate = candidate.mid(hash + 1);
    else if (candidate.contains(QLatin1Char('/')))
        candidate = candidate.section(QLatin1Char('?'), 0, 0).section(QLatin1Char('/'), -1);
    return token.match(candidate).hasMatch() ? candidate : QString();
}

bool RoomController::redeemInvite(const QString &text)
{
    const QString token = inviteToken(text);
    if (token.isEmpty() || m_moderating)
        return false;
    m_moderating = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    m_api->post(QStringLiteral("/api/native/v1/invites/redeem"), {{QStringLiteral("token"), token}}, this,
                [this](const QJsonObject &answer, const ApiError *error) {
        m_moderating = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        emit sendChanged();
        const QString roomId = answer.value(QLatin1StringView("roomId")).toString();
        if (!error && isUuid(roomId))
            emit invitationAccepted(roomId);
    });
    return true;
}

void RoomController::removeFromQueue(const QString &itemId)
{
    if (!isUuid(itemId))
        return;
    queueAction(QStringLiteral("/api/native/v1/rooms/%1/queue/%2").arg(m_roomId, itemId), true);
}

void RoomController::playFromQueue(const QString &itemId)
{
    if (!isUuid(itemId) || !canControl() || m_queueing)
        return;
    // Shown and loaded at once; the server's answer follows.
    for (qsizetype i = 0; i < m_queue.size(); ++i) {
        const QVariantMap item = m_queue[i].toMap();
        if (item.value(QStringLiteral("id")).toString() != itemId)
            continue;
        const QString url = item.value(QStringLiteral("url")).toString();
        if (!std::exchange(m_goingBack, false))
            rememberSource(m_room.url, m_media);
        m_optimisticUrl = url;
        m_optimisticItem = itemId;
        m_optimisticAge.start();
        m_room.url = url;
        m_queue.removeAt(i);
        // What is known about the track already (its row's details).
        m_media = m_tracks.value(itemId);
        m_embedFor.clear();
        break;
    }
    m_autoplayAge.start();
    emit stateChanged();
    resolveEmbed();
    queueAction(QStringLiteral("/api/native/v1/rooms/%1/queue/%2/play").arg(m_roomId, itemId), false);
}

void RoomController::requestLyrics()
{
    const QString title = m_media.value(QStringLiteral("title")).toString();
    const QString artist = m_media.value(QStringLiteral("author")).toString();
    const QString key = title + u'|' + artist;
    if (key == m_lyricsFor)
        return;
    m_lyricsFor = key;
    if (title.isEmpty() || m_roomId.isEmpty()) {
        m_lyrics.clear();
        emit lyricsChanged();
        return;
    }
    m_lyrics = {{QStringLiteral("state"), QStringLiteral("loading")}};
    emit lyricsChanged();
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("title"), title.left(200));
    query.addQueryItem(QStringLiteral("artist"), artist.left(120));
    const double length = m_media.value(QStringLiteral("duration")).toDouble();
    if (length > 0)
        query.addQueryItem(QStringLiteral("duration"), QString::number(qRound(length)));
    m_api->get(QStringLiteral("/api/native/v1/lyrics?") + query.toString(QUrl::FullyEncoded), this,
               [this, key](const QJsonObject &body, const ApiError *error) {
        if (key != m_lyricsFor)
            return;
        const QJsonObject found = body.value(QLatin1StringView("lyrics")).toObject();
        QVariantList synced;
        for (const QJsonValue &value : found.value(QLatin1StringView("synced")).toArray()) {
            const QJsonObject line = value.toObject();
            synced.append(QVariantMap{{QStringLiteral("time"), line.value(QLatin1StringView("time")).toDouble()},
                                      {QStringLiteral("text"), line.value(QLatin1StringView("text")).toString().left(300)}});
            if (synced.size() >= 1000)
                break;
        }
        const QString plain = found.value(QLatin1StringView("plain")).toString().left(20000);
        if (error || (synced.isEmpty() && plain.isEmpty() && !found.value(QLatin1StringView("instrumental")).toBool())) {
            // The server may not reach LRCLIB (it refuses some data centres): ask it from here.
            requestLyricsDirect(key, m_media.value(QStringLiteral("title")).toString(),
                                m_media.value(QStringLiteral("author")).toString(),
                                m_media.value(QStringLiteral("duration")).toDouble());
            return;
        }
        setLyrics(key, synced, plain, found.value(QLatin1StringView("instrumental")).toBool());
    });
}

void RoomController::setLyrics(const QString &key, const QVariantList &synced, const QString &plain, bool instrumental)
{
    if (key != m_lyricsFor)
        return;
    const bool any = !synced.isEmpty() || !plain.isEmpty() || instrumental;
    m_lyrics = {{QStringLiteral("state"), any ? QStringLiteral("ready") : QStringLiteral("none")},
                {QStringLiteral("synced"), synced},
                {QStringLiteral("plain"), plain},
                {QStringLiteral("instrumental"), instrumental}};
    emit lyricsChanged();
}

QVariantList RoomController::parseLrc(const QString &lrc)
{
    static const QRegularExpression stamp(QStringLiteral(R"(\[(\d{1,3}):(\d{1,2}(?:[.:]\d{1,3})?)\])"));
    static const QRegularExpression tags(QStringLiteral(R"(\[[^\]]*\])"));
    QList<QPair<double, QString>> lines;
    for (const QString &raw : lrc.split(u'\n')) {
        QString text = raw;
        text.remove(tags);
        text = text.trimmed().left(300);
        auto it = stamp.globalMatch(raw);
        while (it.hasNext()) {
            const auto m = it.next();
            QString seconds = m.captured(2);
            seconds.replace(u':', u'.');
            const double time = m.captured(1).toDouble() * 60 + seconds.toDouble();
            if (time >= 0 && time < 172800)
                lines.append({std::round(time * 100) / 100, text});
        }
        if (lines.size() >= 1000)
            break;
    }
    std::stable_sort(lines.begin(), lines.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList out;
    for (const auto &line : lines)
        out.append(QVariantMap{{QStringLiteral("time"), line.first}, {QStringLiteral("text"), line.second}});
    return out;
}

QString RoomController::lyricsSearchTitle(const QString &title)
{
    static const QRegularExpression extra(QStringLiteral(R"(\s*[(\[][^)\]]*(?:feat\.?|ft\.|from|prod\.?|remaster|version|live|edit)[^)\]]*[)\]])"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tail(QStringLiteral(R"(\s+-\s+(?:remaster|live|radio edit).*$)"), QRegularExpression::CaseInsensitiveOption);
    QString out = title;
    out.remove(extra);
    out.remove(tail);
    return out.simplified();
}

void RoomController::requestLyricsDirect(const QString &key, const QString &title, const QString &artist, double length)
{
    const QString name = lyricsSearchTitle(title).left(200);
    if (name.isEmpty()) {
        setLyrics(key, {}, {}, false);
        return;
    }
    if (!m_lyricsNet)
        m_lyricsNet = new QNetworkAccessManager(this);
    QUrl url(QStringLiteral("https://lrclib.net/api/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("track_name"), name);
    if (!artist.isEmpty())
        query.addQueryItem(QStringLiteral("artist_name"), artist.left(120));
    url.setQuery(query);
    QNetworkRequest request(url);
    // Only the track's title, artist and length leave this computer.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Katsodi (https://katsodi.watch)"));
    request.setTransferTimeout(8000);
    QNetworkReply *reply = m_lyricsNet->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, length] {
        reply->deleteLater();
        if (key != m_lyricsFor)
            return;
        const QByteArray body = reply->error() == QNetworkReply::NoError ? reply->read(2 * 1024 * 1024) : QByteArray();
        const QJsonArray found = QJsonDocument::fromJson(body).array();
        // Timed lyrics first, then the closest length (within 8 s when known).
        QJsonObject best;
        int bestScore = -1;
        for (const QJsonValue &value : found) {
            const QJsonObject record = value.toObject();
            const double duration = record.value(QLatin1StringView("duration")).toDouble();
            if (length > 0 && duration > 0 && std::abs(duration - length) > 8)
                continue;
            const bool timed = record.value(QLatin1StringView("syncedLyrics")).isString();
            const bool words = record.value(QLatin1StringView("plainLyrics")).isString();
            const int score = (timed ? 2 : 0) + (words ? 1 : 0);
            if (score > bestScore) {
                bestScore = score;
                best = record;
            }
        }
        const QVariantList synced = parseLrc(best.value(QLatin1StringView("syncedLyrics")).toString().left(200000));
        setLyrics(key, synced, best.value(QLatin1StringView("plainLyrics")).toString().trimmed().left(20000),
                  best.value(QLatin1StringView("instrumental")).toBool());
    });
}

void RoomController::rememberSource(const QString &previousUrl, const QVariantMap &previousMedia)
{
    if (previousUrl.isEmpty())
        return;
    if (!m_history.isEmpty() && m_history.first().toMap().value(QStringLiteral("url")).toString() == previousUrl)
        return;
    m_history.prepend(QVariantMap{{QStringLiteral("url"), previousUrl}, {QStringLiteral("media"), previousMedia}});
    while (m_history.size() > 50)
        m_history.removeLast();
}

bool RoomController::previous()
{
    if (!canControl() || ownMusic() || m_history.isEmpty() || m_queueing)
        return false;
    const QString url = m_history.first().toMap().value(QStringLiteral("url")).toString();
    m_history.removeFirst();
    m_autoplayAge.start();
    m_goingBack = true;
    emit stateChanged();
    if (playNow(url))
        return true;
    m_goingBack = false;
    return false;
}

bool RoomController::takeAutoplay()
{
    if (!m_autoplayAge.isValid() || m_autoplayAge.elapsed() > 15000)
        return false;
    m_autoplayAge.invalidate();
    return true;
}

void RoomController::applyLiveMedia(const QJsonObject &meta)
{
    const QString title = meta.value(QLatin1StringView("title")).toString().simplified().left(200);
    if (title.isEmpty())
        return;
    QVariantMap next = m_media;
    next.insert(QStringLiteral("title"), title);
    const QString artist = meta.value(QLatin1StringView("artist")).toString().simplified().left(120);
    if (!artist.isEmpty())
        next.insert(QStringLiteral("author"), artist);
    const QUrl cover(meta.value(QLatin1StringView("cover")).toString(), QUrl::StrictMode);
    if (cover.isValid() && cover.scheme() == QLatin1StringView("https"))
        next.insert(QStringLiteral("cover"), cover.toString());
    const double length = meta.value(QLatin1StringView("duration")).toDouble();
    if (length > 0 && length < 172800)
        next.insert(QStringLiteral("duration"), length);
    if (next == m_media)
        return;
    m_media = next;
    emit stateChanged();
}

void RoomController::removeDuplicates()
{
    if (m_roomId.isEmpty() || m_queueing || !m_joined)
        return;
    QSet<QString> seen;
    QStringList doomed;
    for (const QVariant &value : m_queue) {
        const QVariantMap item = value.toMap();
        const QString url = item.value(QStringLiteral("url")).toString();
        if (seen.contains(url) || url == m_room.url)
            doomed.append(item.value(QStringLiteral("id")).toString());
        seen.insert(url);
    }
    if (doomed.isEmpty())
        return;
    m_queueing = true;
    emit sendChanged();
    // One at a time (the server checks each), then a fresh snapshot.
    auto remaining = std::make_shared<QStringList>(doomed);
    auto step = std::make_shared<std::function<void()>>();
    const quint64 generation = m_generation;
    *step = [this, remaining, generation, step]() {
        if (generation != m_generation)
            return;
        if (remaining->isEmpty()) {
            m_queueing = false;
            emit sendChanged();
            load(true);
            return;
        }
        const QString id = remaining->takeFirst();
        m_api->del(QStringLiteral("/api/native/v1/rooms/%1/queue/%2").arg(m_roomId, id), this,
                   [step](const QJsonObject &, const ApiError *) { (*step)(); });
    };
    (*step)();
}

void RoomController::mixQueue()
{
    if (!canControl() || m_room.format != QLatin1StringView("music"))
        return;
    queueAction(QStringLiteral("/api/native/v1/rooms/%1/queue/mix").arg(m_roomId), false);
}

bool RoomController::setPlayback(const QString &state, double position)
{
    // An "own" music room never publishes this device's playback.
    if (!canControl() || ownMusic() || m_steering || syncKind().isEmpty()
        || (state != QLatin1StringView("playing") && state != QLatin1StringView("paused"))
        || !std::isfinite(position) || position < 0 || position > 172800)
        return false;
    m_steering = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/playback").arg(m_roomId),
                QJsonObject{{QStringLiteral("source"), m_room.url},
                            {QStringLiteral("state"), state},
                            {QStringLiteral("position"), std::round(position * 1000) / 1000}},
                this, [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_steering = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        emit sendChanged();
        load(false);
    });
    return true;
}

bool RoomController::queueSourceTracks()
{
    // A playlist goes in once per session (pressing again would queue it twice).
    if (m_importedSources.contains(m_room.url) || !addToQueue(m_room.url))
        return false;
    m_importedSources.insert(m_room.url);
    // Nothing plays on the timeline yet (the source is the playlist itself):
    // the host starts its first track once it is in the queue.
    m_playFirst = canControl() && syncKind().isEmpty();
    return true;
}

bool RoomController::playNow(const QString &url)
{
    if (!canControl() || !addToQueue(url))
        return false;
    m_playNow = url.trimmed();
    return true;
}

namespace {
QString supportKey(const QJsonObject &support)
{
    if (support.value(QLatin1StringView("companion")).toBool())
        return QStringLiteral("mediaSupportCompanion");
    const bool sync = support.value(QLatin1StringView("sync")).toBool();
    if (sync && support.value(QLatin1StringView("seek")).toBool())
        return QStringLiteral("mediaSupportSync");
    if (sync)
        return QStringLiteral("mediaSupportPause");
    if (support.value(QLatin1StringView("embed")).toBool())
        return QStringLiteral("mediaSupportOwn");
    return QStringLiteral("mediaSupportNone");
}
QString capitalized(const QString &word)
{
    return word.isEmpty() ? word : word.left(1).toUpper() + word.mid(1);
}
} // namespace

/**
 * Short facts from the server's scan of a page or stream (MediaScan in
 * src/lib/media-support.ts; scanFacts in src/components/media-preview.tsx):
 * each is a string key with an optional value, or plain text.
 */
static QVariantList scanFacts(const QJsonObject &scan)
{
    QVariantList facts;
    auto text = [&](const QString &value) {
        const QString clean = value.simplified().left(80);
        if (!clean.isEmpty())
            facts.append(QVariantMap{{QStringLiteral("text"), clean}});
    };
    auto key = [&](const char *name, const QString &value = QString()) {
        facts.append(QVariantMap{{QStringLiteral("key"), QString::fromLatin1(name)}, {QStringLiteral("value"), value}});
    };
    const QJsonObject stream = scan.value(QLatin1StringView("stream")).toObject();
    if (!stream.isEmpty()) {
        text(stream.value(QLatin1StringView("format")).toString() == QLatin1StringView("hls") ? QStringLiteral("HLS") : QStringLiteral("DASH"));
        const QString timing = stream.value(QLatin1StringView("timing")).toString();
        if (timing == QLatin1StringView("live")) key("mediaScanLive");
        else if (timing == QLatin1StringView("event")) key("mediaScanEvent");
        else if (timing == QLatin1StringView("vod")) key("mediaScanVod");
        const int seconds = stream.value(QLatin1StringView("durationSeconds")).toInt();
        if (seconds > 0)
            text(seconds >= 3600 ? QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(seconds % 3600 / 60, 2, 10, QChar(u'0')).arg(seconds % 60, 2, 10, QChar(u'0'))
                                 : QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar(u'0')));
        const int renditions = stream.value(QLatin1StringView("renditions")).toInt();
        if (renditions > 1) key("mediaScanRenditions", QString::number(renditions));
        const int height = stream.value(QLatin1StringView("maxHeight")).toInt();
        if (height > 0) text(QStringLiteral("%1p").arg(height));
        if (stream.value(QLatin1StringView("audioOnly")).toBool()) key("mediaScanAudioOnly");
        const QJsonArray features = stream.value(QLatin1StringView("features")).toArray();
        if (features.contains(QStringLiteral("hdr"))) text(QStringLiteral("HDR"));
        if (features.contains(QStringLiteral("subtitles"))) key("mediaScanCaptions");
        if (features.contains(QStringLiteral("alternateAudio"))) key("mediaScanTracks");
        if (features.contains(QStringLiteral("adMarkers"))) key("mediaScanAdMarkers");
        const QString protection = stream.value(QLatin1StringView("protection")).toString();
        if (protection == QLatin1StringView("none")) key("mediaScanClear");
        else if (protection == QLatin1StringView("aes-128")) text(QStringLiteral("AES-128"));
        else if (protection == QLatin1StringView("sample-aes")) text(QStringLiteral("SAMPLE-AES"));
        else {
            QStringList systems;
            for (const QJsonValue &system : stream.value(QLatin1StringView("drmSystems")).toArray())
                systems.append(system.toString().simplified().left(20));
            text(systems.isEmpty() ? QStringLiteral("DRM") : QStringLiteral("DRM (%1)").arg(systems.mid(0, 4).join(QStringLiteral(", "))));
        }
        return facts;
    }
    for (const QJsonValue &player : scan.value(QLatin1StringView("players")).toArray())
        if (facts.size() < 8) text(player.toString());
    const int video = scan.value(QLatin1StringView("video")).toInt(), audio = scan.value(QLatin1StringView("audio")).toInt();
    if (video > 0) key("mediaScanVideo", QString::number(qMin(video, 99)));
    if (audio > 0) key("mediaScanAudio", QString::number(qMin(audio, 99)));
    for (const QJsonValue &format : scan.value(QLatin1StringView("formats")).toArray())
        text(format.toString().left(8).toUpper());
    if (scan.value(QLatin1StringView("captions")).toBool()) key("mediaScanCaptions");
    QStringList embeds;
    for (const QJsonValue &host : scan.value(QLatin1StringView("embeds")).toArray())
        if (embeds.size() < 6) embeds.append(host.toString().simplified().left(80));
    if (!embeds.isEmpty()) key("mediaScanEmbeds", embeds.join(QStringLiteral(", ")));
    if (scan.value(QLatin1StringView("ads")).toBool()) key("mediaScanAds");
    return facts;
}

QVariantMap RoomController::linkCheckFrom(const QJsonObject &media)
{
    static const QStringList statuses{QStringLiteral("ready"), QStringLiteral("lookup"), QStringLiteral("companion"),
                                      QStringLiteral("blocked"), QStringLiteral("unsupported"), QStringLiteral("unverified"),
                                      QStringLiteral("invalid"), QStringLiteral("unavailable"), QStringLiteral("stream"),
                                      QStringLiteral("protected")};
    static const QStringList types{QStringLiteral("video"), QStringLiteral("live"), QStringLiteral("clip"),
                                   QStringLiteral("playlist"), QStringLiteral("track"), QStringLiteral("album"),
                                   QStringLiteral("episode"), QStringLiteral("file"), QStringLiteral("title")};
    static const QHash<QString, QString> limitKeys{
        {QStringLiteral("livePauseOnly"), QStringLiteral("mediaLimitLive")},
        {QStringLiteral("perPersonOnWebsite"), QStringLiteral("mediaLimitWebsite")},
        {QStringLiteral("perPersonEverywhere"), QStringLiteral("mediaLimitEverywhere")},
        {QStringLiteral("noSyncFile"), QStringLiteral("mediaLimitFile")},
        {QStringLiteral("vkExportCode"), QStringLiteral("mediaLimitVk")},
        {QStringLiteral("streamNoPlayer"), QStringLiteral("mediaLimitStream")},
        {QStringLiteral("encrypted"), QStringLiteral("mediaLimitEncrypted")},
        {QStringLiteral("drm"), QStringLiteral("mediaLimitDrm")},
        {QStringLiteral("botProtection"), QStringLiteral("mediaLimitBot")},
        {QStringLiteral("accessDenied"), QStringLiteral("mediaLimitDenied")},
        {QStringLiteral("embedBlocked"), QStringLiteral("mediaLimitFrame")},
        {QStringLiteral("originalPage"), QStringLiteral("mediaLimitOriginal")},
        {QStringLiteral("discoveredPlayer"), QStringLiteral("mediaLimitDiscovered")},
        {QStringLiteral("noPlayerFound"), QStringLiteral("mediaLimitNoPlayer")}};
    const QString status = media.value(QLatin1StringView("status")).toString();
    if (!statuses.contains(status))
        return {{QStringLiteral("state"), QStringLiteral("network")}};
    QVariantMap out{{QStringLiteral("state"), QStringLiteral("done")},
                    {QStringLiteral("status"), status},
                    {QStringLiteral("statusKey"), QStringLiteral("mediaStatus") + capitalized(status)},
                    {QStringLiteral("providerName"), media.value(QLatin1StringView("providerName")).toString().simplified().left(80)}};
    const QString type = media.value(QLatin1StringView("mediaType")).toString();
    out.insert(QStringLiteral("typeKey"), types.contains(type) ? QStringLiteral("mediaType") + capitalized(type) : QString());
    // Details are the provider's oEmbed text: bounded, the cover https only.
    const QJsonObject details = media.value(QLatin1StringView("details")).toObject();
    out.insert(QStringLiteral("title"), details.value(QLatin1StringView("title")).toString().simplified().left(200));
    out.insert(QStringLiteral("author"), details.value(QLatin1StringView("author")).toString().simplified().left(120));
    const QUrl cover(details.value(QLatin1StringView("thumbnail")).toString(), QUrl::StrictMode);
    out.insert(QStringLiteral("cover"), cover.isValid() && cover.scheme() == QLatin1StringView("https") && cover.userInfo().isEmpty()
                                            ? cover.toString() : QString());
    const QUrl url(media.value(QLatin1StringView("url")).toString(), QUrl::StrictMode);
    const bool safeUrl = url.isValid() && url.scheme() == QLatin1StringView("https");
    out.insert(QStringLiteral("url"), safeUrl ? url.toString() : QString());
    QVariantList clients;
    const QJsonObject support = media.value(QLatin1StringView("support")).toObject();
    for (const auto &[client, label] : {std::pair{"web", "mediaClientWeb"}, std::pair{"desktop", "mediaClientDesktop"},
                                         std::pair{"android", "mediaClientAndroid"}})
        clients.append(QVariantMap{{QStringLiteral("labelKey"), QString::fromLatin1(label)},
                                   {QStringLiteral("supportKey"), supportKey(support.value(QLatin1StringView(client)).toObject())},
                                   {QStringLiteral("here"), QLatin1StringView(client) == QLatin1StringView("desktop")}});
    out.insert(QStringLiteral("clients"), status == QLatin1StringView("invalid") ? QVariantList{} : clients);
    QStringList limits;
    for (const QJsonValue &limit : media.value(QLatin1StringView("limitations")).toArray()) {
        const QString key = limitKeys.value(limit.toString());
        if (!key.isEmpty() && !limits.contains(key))
            limits.append(key);
    }
    out.insert(QStringLiteral("limits"), limits);
    // A player found on the page is never called "official".
    const QJsonArray raw = media.value(QLatin1StringView("limitations")).toArray();
    if (status == QLatin1StringView("ready") && raw.contains(QStringLiteral("originalPage")))
        out.insert(QStringLiteral("statusKey"), QStringLiteral("mediaStatusSourcePage"));
    else if (status == QLatin1StringView("ready") && raw.contains(QStringLiteral("discoveredPlayer")))
        out.insert(QStringLiteral("statusKey"), QStringLiteral("mediaStatusDiscovered"));
    const QJsonObject scan = media.value(QLatin1StringView("scan")).toObject();
    out.insert(QStringLiteral("facts"), scan.isEmpty() ? QVariantList{} : scanFacts(scan));
    out.insert(QStringLiteral("factsKey"), scan.value(QLatin1StringView("stream")).isObject() ? QStringLiteral("mediaScanStream")
                                                                                             : QStringLiteral("mediaScanPage"));
    out.insert(QStringLiteral("canAdd"), status == QLatin1StringView("ready") || status == QLatin1StringView("lookup")
                                             || status == QLatin1StringView("companion") || status == QLatin1StringView("unverified")
                                             || status == QLatin1StringView("stream"));
    out.insert(QStringLiteral("openSite"), safeUrl && (status == QLatin1StringView("blocked") || status == QLatin1StringView("unsupported")
                                                       || status == QLatin1StringView("unavailable")));
    return out;
}

void RoomController::checkLink(const QString &url)
{
    ++m_linkGeneration; // an older answer no longer applies
    m_linkDelay.stop();
    m_linkPending = url.trimmed();
    if (m_linkPending.isEmpty() || m_roomId.isEmpty() || !m_joined) {
        m_linkCheck.clear();
    } else if (!isAcceptableSource(m_linkPending)) {
        // Invalid links never leave the app.
        m_linkCheck = linkCheckFrom(QJsonObject{{QStringLiteral("status"), QStringLiteral("invalid")}});
    } else {
        m_linkCheck = {{QStringLiteral("state"), QStringLiteral("checking")}};
        m_linkDelay.start();
    }
    emit linkCheckChanged();
}

void RoomController::sendLinkCheck()
{
    if (m_linkPending.isEmpty() || m_roomId.isEmpty())
        return;
    const quint64 generation = m_linkGeneration;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/resolve").arg(m_roomId),
                QJsonObject{{QStringLiteral("url"), m_linkPending}}, this,
                [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_linkGeneration)
            return;
        m_linkCheck = error ? QVariantMap{{QStringLiteral("state"), QStringLiteral("network")}}
                            : linkCheckFrom(body.value(QLatin1StringView("media")).toObject());
        emit linkCheckChanged();
    });
}

bool RoomController::addToQueue(const QString &url)
{
    if (m_roomId.isEmpty() || m_queueing || !m_joined || !isAcceptableSource(url) || !canAddQueue())
        return false;
    m_queueing = true;
    m_actionErrorKey.clear();
    m_lastImport.clear(); // the result shown is this one's
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/queue").arg(m_roomId),
                QJsonObject{{QStringLiteral("url"), url.trimmed()}}, this,
                [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_queueing = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        const QJsonObject imported = body.value(QLatin1StringView("imported")).toObject();
        const QJsonObject list = imported.value(QLatin1StringView("playlist")).toObject();
        const QString listTitle = list.value(QLatin1StringView("title")).toString().simplified().left(200);
        if (!listTitle.isEmpty()) {
            const QUrl cover(list.value(QLatin1StringView("cover")).toString(), QUrl::StrictMode);
            m_playlist = {{QStringLiteral("title"), listTitle},
                          {QStringLiteral("owner"), list.value(QLatin1StringView("owner")).toString().simplified().left(120)},
                          {QStringLiteral("cover"), cover.isValid() && cover.scheme() == QLatin1StringView("https") ? cover.toString() : QString()}};
            m_preferences->setRoomPlaylist(m_roomId, m_playlist);
            emit stateChanged();
        }
        m_lastImport = imported.isEmpty() ? QVariantMap{}
                                          : QVariantMap{{QStringLiteral("added"), imported.value(QLatin1StringView("added")).toInt()},
                                                        {QStringLiteral("found"), imported.value(QLatin1StringView("found")).toInt()},
                                                        {QStringLiteral("capped"), imported.value(QLatin1StringView("capped")).toBool()}};
        if (error)
            m_playFirst = false;
        emit sendChanged();
        if (!error) {
            emit queued();
            load(false);
        }
    });
    return true;
}

QString RoomController::allowedStream(const QJsonObject &stream, const QString &roomUrl)
{
    // Only the link the room already holds, read by the server as clear HLS:
    // nothing taken from a page, nothing protected.
    const QString src = stream.value(QLatin1StringView("src")).toString();
    const QUrl url(src, QUrl::StrictMode);
    if (src.isEmpty() || src.size() > 2048 || src != roomUrl.trimmed() || url.scheme() != QLatin1StringView("https")
        || !url.userInfo().isEmpty() || url.host().isEmpty()
        || stream.value(QLatin1StringView("format")).toString() != QLatin1StringView("hls")
        || syncSource(src) != QLatin1StringView("stream"))
        return {};
    return src;
}

QString RoomController::allowedEmbed(const QJsonObject &player, QString *provider, QString *kind)
{
    if (player.value(QLatin1StringView("kind")).toString() != QLatin1StringView("iframe"))
        return {};
    const QString src = player.value(QLatin1StringView("src")).toString();
    const QUrl url(src, QUrl::StrictMode);
    if (src.size() > 2048 || url.scheme() != QLatin1StringView("https") || !url.userInfo().isEmpty() || url.host().isEmpty())
        return {};
    if (kind)
        *kind = QStringLiteral("embed");
    const QString host = url.host().toLower();
    static const QRegularExpression spotify(QStringLiteral(R"(^/embed/(track|album|playlist|episode|show|artist)/[A-Za-z0-9]{22}/?$)"));
    if (host == QLatin1StringView("open.spotify.com") && spotify.match(url.path()).hasMatch()) {
        *provider = QStringLiteral("Spotify");
        return src;
    }
    if ((host == QLatin1StringView("vk.com") || host == QLatin1StringView("vk.ru") || host == QLatin1StringView("vkvideo.ru"))
        && url.path() == QLatin1StringView("/video_ext.php")) {
        *provider = QStringLiteral("VK");
        return src;
    }
    // Playlists: SoundCloud's widget (sets) and YouTube's playlist player.
    if (host == QLatin1StringView("w.soundcloud.com") && url.path() == QLatin1StringView("/player/")) {
        *provider = QStringLiteral("SoundCloud");
        return src;
    }
    if (host == QLatin1StringView("www.youtube.com") && url.path() == QLatin1StringView("/embed/videoseries")) {
        *provider = QStringLiteral("YouTube");
        return src;
    }
    // Twitch: channels, past broadcasts and clips (the server names our pages as parents).
    if ((host == QLatin1StringView("player.twitch.tv") && url.path() == QLatin1StringView("/"))
        || (host == QLatin1StringView("clips.twitch.tv") && url.path() == QLatin1StringView("/embed"))) {
        *provider = QStringLiteral("Twitch");
        return src;
    }
    // TikTok's embed player (its postMessage API keeps the room in step).
    static const QRegularExpression tiktok(QStringLiteral(R"(^/player/v1/\d{15,21}/?$)"));
    if (host == QLatin1StringView("www.tiktok.com") && tiktok.match(url.path()).hasMatch()) {
        *provider = QStringLiteral("TikTok");
        return src;
    }
    // Players without an API, kept in step through the <video> in their frame.
    static const QRegularExpression kick(QStringLiteral(R"(^/(?:video/[0-9a-fA-F-]{36}|[A-Za-z0-9_-]{2,40})/?$)"));
    static const QRegularExpression drive(QStringLiteral(R"(^/file/d/[A-Za-z0-9_-]{20,80}/preview$)"));
    static const QRegularExpression rutube(QStringLiteral(R"(^/play/embed/[0-9a-f]{32}/?$)"));
    static const QRegularExpression ok(QStringLiteral(R"(^/videoembed/\d{3,20}/?$)"));
    const QString path = url.path();
    const QString name = host == QLatin1StringView("player.kick.com") && kick.match(path).hasMatch() ? QStringLiteral("Kick")
                         : host == QLatin1StringView("drive.google.com") && drive.match(path).hasMatch() ? QStringLiteral("Google Drive")
                         : host == QLatin1StringView("rutube.ru") && rutube.match(path).hasMatch() ? QStringLiteral("Rutube")
                         : host == QLatin1StringView("ok.ru") && ok.match(path).hasMatch() ? QStringLiteral("OK")
                         : QString();
    if (!name.isEmpty()) {
        *provider = name;
        return src;
    }
    // A player the server found on a public page (the site's own page or a
    // provider player it declares): played per person in a sandboxed frame,
    // named by its host, never as an official integration.
    const QString presentation = player.value(QLatin1StringView("presentation")).toString();
    if (kind && (presentation == QLatin1StringView("discovered") || presentation == QLatin1StringView("source-page"))) {
        *provider = host;
        *kind = QStringLiteral("page");
        return src;
    }
    return {};
}

bool RoomController::isPlaylistLink(const QString &input)
{
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    if (url.scheme() != QLatin1StringView("https"))
        return false;
    const QString host = url.host().toLower();
    static const QRegularExpression spotify(QStringLiteral(R"(^(?:/intl-[a-z-]+)?/(playlist|album)/[A-Za-z0-9]{22}/?$)"));
    if (host == QLatin1StringView("open.spotify.com"))
        return spotify.match(url.path()).hasMatch();
    if (host == QLatin1StringView("www.youtube.com") || host == QLatin1StringView("youtube.com")
        || host == QLatin1StringView("m.youtube.com") || host == QLatin1StringView("music.youtube.com"))
        return url.path() == QLatin1StringView("/playlist") && QUrlQuery(url).hasQueryItem(QStringLiteral("list"));
    static const QRegularExpression set(QStringLiteral(R"(^/[^/]+/sets/[^/]+/?$)"));
    if (host == QLatin1StringView("soundcloud.com") || host == QLatin1StringView("www.soundcloud.com")
        || host == QLatin1StringView("m.soundcloud.com"))
        return set.match(url.path()).hasMatch();
    return false;
}

bool RoomController::sourceIsPlaylist() const
{
    return isPlaylistLink(m_room.url);
}

void RoomController::loadTracks()
{
    if (m_tracksBusy || m_roomId.isEmpty() || !m_joined)
        return;
    // The first queue item without details yet; a window of 40 from there.
    int first = -1;
    for (int i = 0; i < m_queue.size(); ++i)
        if (!m_tracks.contains(m_queue[i].toMap().value(QStringLiteral("id")).toString())) {
            first = i;
            break;
        }
    if (first < 0)
        return;
    m_tracksBusy = true;
    const QString roomId = m_roomId;
    m_api->get(QStringLiteral("/api/native/v1/rooms/%1/tracks?offset=%2&limit=40").arg(roomId).arg(first), this,
               [this, roomId, first](const QJsonObject &body, const ApiError *error) {
        if (roomId != m_roomId)
            return;
        m_tracksBusy = false;
        if (error) {
            // Not offered by this server (an older one) or failing: mark the
            // window as looked up so the list shows links instead of retrying.
            for (int i = first; i < qMin(first + 40, int(m_queue.size())); ++i) {
                const QString id = m_queue[i].toMap().value(QStringLiteral("id")).toString();
                if (!m_tracks.contains(id))
                    m_tracks.insert(id, {});
            }
        } else {
            for (const QJsonValue &value : body.value(QLatin1StringView("items")).toArray()) {
                const QJsonObject item = value.toObject();
                const QString id = item.value(QLatin1StringView("id")).toString();
                if (!isUuid(id))
                    continue;
                QVariantMap details = mediaFrom(item.value(QLatin1StringView("details")).toObject());
                m_tracks.insert(id, details);
            }
            // Items the answer skipped are not asked for again.
            for (int i = first; i < qMin(first + 40, int(m_queue.size())); ++i)
                if (!m_tracks.contains(m_queue[i].toMap().value(QStringLiteral("id")).toString()))
                    m_tracks.insert(m_queue[i].toMap().value(QStringLiteral("id")).toString(), {});
        }
        ++m_tracksVersion;
        emit tracksChanged();
        if (!error)
            loadTracks();
    });
}

QVariantMap RoomController::mediaFrom(const QJsonObject &details)
{
    const QString title = details.value(QLatin1StringView("title")).toString().simplified().left(200);
    if (title.isEmpty())
        return {};
    const QUrl cover(details.value(QLatin1StringView("thumbnail")).toString(), QUrl::StrictMode);
    return {{QStringLiteral("title"), title},
            {QStringLiteral("author"), details.value(QLatin1StringView("author")).toString().simplified().left(120)},
            {QStringLiteral("provider"), details.value(QLatin1StringView("provider")).toString().left(60)},
            {QStringLiteral("duration"), qBound(0.0, details.value(QLatin1StringView("duration")).toDouble(), 172800.0)},
            {QStringLiteral("cover"), cover.isValid() && cover.scheme() == QLatin1StringView("https") ? cover.toString() : QString()}};
}

void RoomController::resolveEmbed()
{
    // Every source gets its "now playing" details; VK, Twitch and the
    // players without an API ("frame") sync through the player the server
    // resolves, a direct HLS stream plays once the server has read it as
    // clear, other synchronized sources play their link directly, the rest
    // may embed (a player found on a public page included).
    const QString kind = syncKind();
    const bool wantsStream = kind == QLatin1StringView("stream");
    const bool wantsEmbed = kind.isEmpty() || kind == QLatin1StringView("vk") || kind == QLatin1StringView("twitch")
                            || kind == QLatin1StringView("frame");
    const QString source = m_joined && !m_room.closed ? playing() : QString();
    if (source == m_embedFor)
        return;
    m_embedFor = source;
    m_embedUrl.clear();
    m_embedProvider.clear();
    m_embedKind = QStringLiteral("embed");
    m_media.clear();
    if (source.isEmpty())
        return;
    const QString roomId = m_roomId;
    if (ownMusic()) {
        // A queued link played for oneself: the registry's answer for that
        // link (the player route resolves only the room's own source).
        m_api->post(QStringLiteral("/api/native/v1/rooms/%1/resolve").arg(roomId), QJsonObject{{QStringLiteral("url"), source}}, this,
                    [this, roomId, source, wantsEmbed, wantsStream, found = kind.isEmpty()](const QJsonObject &body, const ApiError *error) {
            if (error || roomId != m_roomId || source != m_embedFor)
                return;
            const QJsonObject media = body.value(QLatin1StringView("media")).toObject();
            const QVariantMap details = mediaFrom(media.value(QLatin1StringView("details")).toObject());
            if (!details.value(QStringLiteral("title")).toString().isEmpty())
                m_media = details;
            QString provider, embedKind = QStringLiteral("embed"), url;
            if (wantsStream) {
                url = media.value(QLatin1StringView("status")).toString() == QLatin1StringView("stream") ? source : QString();
                provider = QUrl(url).host();
            } else if (wantsEmbed) {
                QJsonObject embed = media.value(QLatin1StringView("embed")).toObject();
                // A player the server found on a page: named so by its limitations.
                const QJsonArray limits = media.value(QLatin1StringView("limitations")).toArray();
                if (limits.contains(QStringLiteral("discoveredPlayer")) || limits.contains(QStringLiteral("originalPage")))
                    embed.insert(QStringLiteral("presentation"), QStringLiteral("discovered"));
                url = allowedEmbed(embed, &provider, found ? &embedKind : nullptr);
            }
            m_embedUrl = url;
            m_embedProvider = provider;
            m_embedKind = embedKind;
            emit stateChanged();
        });
        return;
    }
    m_api->get(QStringLiteral("/api/native/v1/rooms/%1/player").arg(roomId), this,
               [this, roomId, source, wantsEmbed, wantsStream, found = kind.isEmpty()](const QJsonObject &body, const ApiError *error) {
        if (error || roomId != m_roomId || source != m_embedFor)
            return;
        m_media = mediaFrom(body.value(QLatin1StringView("details")).toObject());
        QString provider, embedKind = QStringLiteral("embed");
        QString url;
        if (wantsStream) {
            url = allowedStream(body.value(QLatin1StringView("stream")).toObject(), source);
            provider = QUrl(url).host();
        } else if (wantsEmbed) {
            url = allowedEmbed(body.value(QLatin1StringView("player")).toObject(), &provider,
                               found ? &embedKind : nullptr);
        }
        m_embedUrl = url;
        m_embedProvider = provider;
        m_embedKind = embedKind;
        emit stateChanged();
    });
}

QStringList RoomController::stickers() const
{
    return {QStringLiteral("hey"), QStringLiteral("hype"), QStringLiteral("love"), QStringLiteral("laugh"),
            QStringLiteral("cozy"), QStringLiteral("wow"), QStringLiteral("cry"), QStringLiteral("gg")};
}

bool RoomController::sendSticker(const QString &stickerId)
{
    if (m_roomId.isEmpty() || m_sending || !m_joined || !stickers().contains(stickerId))
        return false;
    m_sending = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/messages").arg(m_roomId),
                QJsonObject{{QStringLiteral("sticker"), stickerId}}, this,
                [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_sending = false;
        if (error)
            m_actionErrorKey = error->code == QLatin1StringView("rate_limited") ? error->messageKey
                                                                                : QStringLiteral("roomSendFailed");
        emit sendChanged();
        if (!error) {
            emit mediaSent();
            load(false);
        }
    });
    return true;
}

QByteArray RoomController::chatImageBytes(const QImage &source, QByteArray *type)
{
    // The server takes up to 2 MiB and re-encodes to WebP anyway: send a
    // JPEG (PNG for transparency) no larger than 2560 px on its long side.
    if (source.isNull())
        return {};
    QImage image = source;
    if (std::max(image.width(), image.height()) > 2560)
        image = image.scaled(2560, 2560, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray data;
    if (image.hasAlphaChannel()) {
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        *type = "image/png";
        if (data.size() <= 2 * 1024 * 1024)
            return data;
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    for (int quality : {90, 80, 70, 55}) {
        data.clear();
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "JPG", quality);
        *type = "image/jpeg";
        if (data.size() <= 2 * 1024 * 1024)
            return data;
    }
    return {};
}

bool RoomController::sendImageBytes(const QByteArray &data, const QByteArray &type)
{
    if (m_roomId.isEmpty() || m_sending || !m_joined || data.isEmpty() || data.size() > 2 * 1024 * 1024)
        return false;
    m_sending = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->postBytes(QStringLiteral("/api/native/v1/rooms/%1/images").arg(m_roomId), data, type, this,
                     [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_sending = false;
        if (error)
            m_actionErrorKey = error->code == QLatin1StringView("rate_limited") ? error->messageKey
                               : error->code == QLatin1StringView("unavailable") ? QStringLiteral("chatImageUnavailable")
                                                                                 : QStringLiteral("chatImageFailed");
        emit sendChanged();
        if (!error) {
            emit mediaSent();
            load(false);
        }
    });
    return true;
}

bool RoomController::sendImageFile(const QUrl &file)
{
    const QString path = file.toLocalFile();
    QFile input(path);
    if (path.isEmpty() || input.size() <= 0 || input.size() > 40 * 1024 * 1024 || !input.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = input.readAll();
    // Small JPEG/PNG/WebP files go as they are; others are converted.
    const QString suffix = QFileInfo(path).suffix().toLower();
    const QByteArray type = suffix == QLatin1StringView("png")    ? QByteArrayLiteral("image/png")
                            : suffix == QLatin1StringView("webp") ? QByteArrayLiteral("image/webp")
                            : suffix == QLatin1StringView("jpg") || suffix == QLatin1StringView("jpeg")
                                ? QByteArrayLiteral("image/jpeg")
                                : QByteArray();
    const QImage image = QImage::fromData(raw);
    if (image.isNull()) {
        m_actionErrorKey = QStringLiteral("chatImageInvalid");
        emit sendChanged();
        return false;
    }
    if (!type.isEmpty() && raw.size() <= 2 * 1024 * 1024 && std::max(image.width(), image.height()) <= 2560)
        return sendImageBytes(raw, type);
    QByteArray converted;
    const QByteArray data = chatImageBytes(image, &converted);
    return sendImageBytes(data, converted);
}

bool RoomController::sendClipboardImage()
{
    const QImage image = QGuiApplication::clipboard()->image();
    if (image.isNull())
        return false;
    QByteArray type;
    const QByteArray data = chatImageBytes(image, &type);
    return sendImageBytes(data, type);
}

void RoomController::inspectQueued(const QString &itemId, const QString &url)
{
    const quint64 generation = ++m_queueInfoGeneration;
    if (itemId.isEmpty() || m_roomId.isEmpty() || !m_joined || !isAcceptableSource(url)) {
        m_queueInfo.clear();
        emit queueInfoChanged();
        return;
    }
    m_queueInfo = {{QStringLiteral("itemId"), itemId}, {QStringLiteral("state"), QStringLiteral("checking")}};
    emit queueInfoChanged();
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/resolve").arg(m_roomId),
                QJsonObject{{QStringLiteral("url"), url.trimmed()}}, this,
                [this, generation, itemId](const QJsonObject &body, const ApiError *error) {
        if (generation != m_queueInfoGeneration)
            return;
        m_queueInfo = error ? QVariantMap{{QStringLiteral("state"), QStringLiteral("network")}}
                            : linkCheckFrom(body.value(QLatin1StringView("media")).toObject());
        m_queueInfo.insert(QStringLiteral("itemId"), itemId);
        emit queueInfoChanged();
    });
}

bool RoomController::setSite(const QString &url)
{
    const QString link = url.trimmed();
    if (m_roomId.isEmpty() || !m_joined || m_siteSaving || !canControl()
        || (!link.isEmpty() && (!isAcceptableSource(link) || !link.startsWith(QLatin1StringView("https://")))))
        return false;
    m_siteSaving = true;
    m_actionErrorKey.clear();
    emit sendChanged();
    const quint64 generation = m_generation;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/site").arg(m_roomId),
                QJsonObject{{QStringLiteral("url"), link}}, this,
                [this, generation](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_siteSaving = false;
        m_actionErrorKey = error ? error->messageKey : QString();
        emit sendChanged();
        if (!error)
            load(false);
    });
    return true;
}

bool RoomController::send(const QString &text, const QString &replyTo)
{
    // A few texts may be on their way at once; a picture or sticker waits its turn.
    if (m_roomId.isEmpty() || m_textsInFlight >= 4 || !m_joined || !isValidMessage(text))
        return false;
    const QString body = text.trimmed();
    m_actionErrorKey.clear();
    // Shown in the chat at once, the composer cleared: no wait for the server.
    MessageRecord pending;
    pending.id = QStringLiteral("pending:%1").arg(++m_pendingSerial);
    pending.senderId = m_viewer;
    pending.body = body;
    pending.kind = QStringLiteral("text");
    pending.createdAt = QDateTime::currentDateTimeUtc();
    const QString reply = isUuid(replyTo) && repliesAvailable() ? replyTo.toLower() : QString();
    pending.replyTo = reply;
    m_chat.addPending(pending);
    ++m_textsInFlight;
    emit sent();
    const quint64 generation = m_generation;
    const QString pendingId = pending.id;
    // Never resent automatically: an ambiguous failure could have succeeded.
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/messages").arg(m_roomId),
                reply.isEmpty() ? QJsonObject{{QStringLiteral("body"), body}}
                                : QJsonObject{{QStringLiteral("body"), body}, {QStringLiteral("replyTo"), reply}},
                this, [this, generation, pendingId, body](const QJsonObject &, const ApiError *error) {
        if (generation != m_generation)
            return;
        m_textsInFlight = std::max(0, m_textsInFlight - 1);
        if (error) {
            m_chat.dropPending(pendingId);
            m_actionErrorKey = error->code == QLatin1StringView("rate_limited")
                                   ? error->messageKey
                                   : QStringLiteral("roomSendFailed");
            emit sendChanged();
            emit sendFailed(body);
            return;
        }
        load(false);
    });
    return true;
}

} // namespace katsodi

namespace katsodi {

// A guest bot's name in the chosen language: "botName" + the username in
// camel case (src/lib/bot-names.ts); without that string, the stored name.
QString RoomController::botName(const QString &username, const QString &fallback) const
{
    if (!m_strings || username.isEmpty())
        return fallback;
    QString key = QStringLiteral("botName");
    for (const QString &part : username.split(QLatin1Char('_'), Qt::SkipEmptyParts))
        key += part.left(1).toUpper() + part.mid(1);
    const QString text = m_strings->text(key);
    return text == key ? fallback : text;
}

} // namespace katsodi
