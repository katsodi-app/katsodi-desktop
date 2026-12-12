#include "presentation/RoomListModel.h"

#include "domain/Text.h"
#include "infrastructure/api/ApiClient.h"

#include <QJsonArray>

namespace katsodi {

RoomListModel::RoomListModel(ApiClient *api, QObject *parent) : QAbstractListModel(parent), m_api(api) {}

void RoomListModel::reload()
{
    const quint64 generation = ++m_generation;
    m_loading = true;
    m_errorKey.clear();
    emit stateChanged();
    m_api->get(QStringLiteral("/api/native/v1/rooms"), this,
               [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_generation)
            return; // a newer reload answered or will answer
        m_loading = false;
        if (error) {
            m_errorKey = error->messageKey;
            emit stateChanged();
            return;
        }
        apply(body);
    });
}

void RoomListModel::reloadForYou(const QString &locale)
{
    const quint64 generation = ++m_forYouGeneration;
    const QString lang = locale == QLatin1StringView("en") || locale == QLatin1StringView("pl") ? locale : QStringLiteral("ru");
    m_api->get(QStringLiteral("/api/native/v1/recommendations?limit=24&locale=") + lang, this,
               [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation == m_forYouGeneration && !error)
            applyForYou(body);
    });
}

void RoomListModel::applyForYou(const QJsonObject &body)
{
    QVariantList out;
    for (const QJsonValue &item : body.value(QLatin1StringView("items")).toArray()) {
        if (out.size() >= 24)
            break;
        const QJsonObject obj = item.toObject();
        const auto room = parseRoom(obj.value(QLatin1StringView("room")).toObject());
        if (!room || room->closed)
            continue;
        const QJsonObject reason = obj.value(QLatin1StringView("reason")).toObject();
        QString key = reason.value(QLatin1StringView("key")).toString();
        if (!key.startsWith(QLatin1StringView("reco")) || key.size() > 32)
            key = QStringLiteral("recoPopular");
        QVariantMap values;
        const QJsonObject given = reason.value(QLatin1StringView("values")).toObject();
        for (auto it = given.begin(); it != given.end(); ++it)
            values.insert(it.key().left(32), it.value().toString().left(120));
        out.append(QVariantMap{{"roomId", room->id}, {"name", room->name}, {"description", room->description},
                               {"format", room->format}, {"visibility", room->visibility}, {"art", room->art},
                               {"fandomId", room->fandomId}, {"url", room->url}, {"createdAt", room->createdAt},
                               {"reasonKey", key}, {"reasonValues", values},
                               {"people", obj.value(QLatin1StringView("people")).toInt()}});
    }
    m_forYou = out;
    emit forYouChanged();
}

void RoomListModel::apply(const QJsonObject &body)
{
    std::vector<RoomRecord> rooms;
    const QJsonArray items = body.value(QLatin1StringView("rooms")).toArray();
    for (const QJsonValue &item : items) {
        if (rooms.size() >= 200)
            break;
        if (auto room = parseRoom(item.toObject()); room && !room->closed)
            rooms.push_back(std::move(*room));
    }
    m_all = std::move(rooms);
    m_loading = false;
    m_errorKey.clear();
    refilter();
    emit stateChanged();
}

void RoomListModel::refilter()
{
    std::vector<int> visible;
    for (int i = 0; i < static_cast<int>(m_all.size()); ++i) {
        const RoomRecord &room = m_all[static_cast<size_t>(i)];
        if (!m_format.isEmpty() && room.format != m_format)
            continue;
        if (!m_query.isEmpty() && !matchesSearch(m_query, {room.name, room.description}))
            continue;
        visible.push_back(i);
    }
    beginResetModel();
    m_visible = std::move(visible);
    endResetModel();
}

void RoomListModel::setFormat(const QString &format)
{
    if (format == m_format || (!format.isEmpty() && format != QLatin1StringView("video")
                               && format != QLatin1StringView("music")))
        return;
    m_format = format;
    refilter();
    emit filterChanged();
}

void RoomListModel::setQuery(const QString &query)
{
    const QString bounded = query.left(200);
    if (bounded == m_query)
        return;
    m_query = bounded;
    refilter();
    emit filterChanged();
}

void RoomListModel::createShared(const QVariantMap &input)
{
    QJsonObject body;
    // musicMode: music rooms only (migration 3400). Only "own" is sent: synced is
    // what the server does without it, and a server from before the mode
    // refuses the field, which would stop every music room being created.
    for (const char *key : {"name", "description", "format", "visibility", "url", "art", "fandomId"}) {
        const QString value = input.value(QLatin1StringView(key)).toString();
        if (!value.isEmpty() || QLatin1StringView(key) == QLatin1StringView("description")
            || QLatin1StringView(key) == QLatin1StringView("url"))
            body.insert(QLatin1StringView(key), value.trimmed());
    }
    if (input.value(QStringLiteral("musicMode")).toString() == QLatin1StringView("own")
        && body.value(QLatin1StringView("format")).toString() == QLatin1StringView("music"))
        body.insert(QStringLiteral("musicMode"), QStringLiteral("own"));
    if (!body.contains(QLatin1StringView("art")))
        body.insert(QStringLiteral("art"), QStringLiteral("orbit"));
    // Not idempotent: no automatic resend after an ambiguous failure.
    const bool own = body.value(QLatin1StringView("musicMode")).toString() == QLatin1StringView("own");
    m_api->post(QStringLiteral("/api/native/v1/rooms"), body, this,
                [this, own](const QJsonObject &reply, const ApiError *error) {
        if (error) {
            // "Everyone their own" before migration 3400 (unavailable), or on a
            // server from before the mode, which refuses the field (invalid_request).
            const bool noMode = own && (error->code == QLatin1StringView("unavailable")
                                        || error->code == QLatin1StringView("invalid_request"));
            emit createFailed(noMode ? QStringLiteral("musicModeUnavailable") : error->messageKey);
            return;
        }
        const QString id = reply.value(QLatin1StringView("id")).toString();
        if (!isUuid(id)) {
            emit createFailed(QStringLiteral("errorServer"));
            return;
        }
        emit created(id.toLower(), reply.value(QLatin1StringView("importFailed")).toBool());
        reload();
    });
}

QVariantMap RoomListModel::room(const QString &id) const
{
    for (const RoomRecord &room : m_all)
        if (room.id == id)
            return {{"roomId", room.id}, {"name", room.name}, {"description", room.description},
                    {"format", room.format}, {"visibility", room.visibility}, {"art", room.art},
                    {"fandomId", room.fandomId}, {"url", room.url},
                    {"createdAt", room.createdAt}};
    return {};
}

QVariantList RoomListModel::roomsOfFandom(const QString &fandomId) const
{
    QVariantList out;
    if (fandomId.isEmpty())
        return out;
    for (const RoomRecord &record : m_all) {
        if (record.fandomId != fandomId)
            continue;
        out.append(room(record.id));
        if (out.size() >= 60)
            break;
    }
    return out;
}

QVariantList RoomListModel::roomsOfFormat(const QString &format, int limit, const QStringList &only) const
{
    QVariantList out;
    const int most = qBound(1, limit, 60);
    if (!only.isEmpty()) {
        for (const QString &id : only) {
            for (const RoomRecord &record : m_all)
                if (record.id == id && (format.isEmpty() || record.format == format))
                    out.append(room(record.id));
            if (out.size() >= most)
                break;
        }
        return out;
    }
    for (const RoomRecord &record : m_all) {
        if (!format.isEmpty() && record.format != format)
            continue;
        out.append(room(record.id));
        if (out.size() >= most)
            break;
    }
    return out;
}

int RoomListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_visible.size());
}

QVariant RoomListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= static_cast<int>(m_visible.size()))
        return {};
    const RoomRecord &room = m_all[static_cast<size_t>(m_visible[static_cast<size_t>(index.row())])];
    switch (role) {
    case IdRole: return room.id;
    case NameRole: return room.name;
    case DescriptionRole: return room.description;
    case FormatRole: return room.format;
    case VisibilityRole: return room.visibility;
    case ArtRole: return room.art;
    case FandomRole: return room.fandomId;
    case CreatedRole: return room.createdAt;
    case UrlRole: return room.url;
    default: return {};
    }
}

QHash<int, QByteArray> RoomListModel::roleNames() const
{
    return {{IdRole, "roomId"}, {NameRole, "name"}, {DescriptionRole, "description"},
            {FormatRole, "format"}, {VisibilityRole, "visibility"}, {ArtRole, "art"},
            {FandomRole, "fandomId"}, {CreatedRole, "createdAt"}, {UrlRole, "url"}};
}

} // namespace katsodi
