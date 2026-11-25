#include "presentation/SearchModel.h"

#include "domain/Text.h"
#include "infrastructure/api/ApiClient.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>
#include <QUrl>
#include "presentation/FandomModel.h"
#include "presentation/RoomListModel.h"

namespace katsodi {

SearchModel::SearchModel(RoomListModel *rooms, FandomModel *fandoms, ApiClient *api, QObject *parent)
    : QAbstractListModel(parent), m_rooms(rooms), m_fandoms(fandoms), m_api(api)
{
    // Videos are asked once typing pauses, not on every letter.
    m_videoTimer.setSingleShot(true);
    m_videoTimer.setInterval(450);
    connect(&m_videoTimer, &QTimer::timeout, this, &SearchModel::searchVideos);
    // The room list reloads in the background; results follow it.
    connect(rooms, &RoomListModel::stateChanged, this, &SearchModel::rebuild);
}

void SearchModel::setQuery(const QString &query)
{
    const QString bounded = query.left(200);
    if (bounded == m_query)
        return;
    m_query = bounded;
    rebuild();
    m_videoTimer.start();
}

void SearchModel::searchVideos()
{
    const QString query = m_query.simplified();
    if (query == m_videosFor && !m_videosFailed)
        return;
    m_videosFor = query;
    const quint64 generation = ++m_videoGeneration;
    if (query.size() < 2 || !m_api) {
        m_videos.clear();
        m_videosLoading = false;
        m_videosFailed = false;
        emit videosChanged();
        return;
    }
    m_videosLoading = true;
    m_videosFailed = false;
    emit videosChanged();
    m_api->get(QStringLiteral("/api/native/v1/search?q=") + QString::fromLatin1(QUrl::toPercentEncoding(query.left(120))),
               this, [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_videoGeneration)
            return;
        m_videosLoading = false;
        m_videosFailed = error != nullptr;
        if (error) // status and code only: nothing personal
            qWarning("video search failed: HTTP %d %s", error->status, qPrintable(error->code));
        m_videos.clear();
        for (const QJsonValue &value : body.value(QLatin1StringView("videos")).toArray()) {
            const QJsonObject video = value.toObject();
            const QUrl url(video.value(QLatin1StringView("url")).toString(), QUrl::StrictMode);
            const QString source = video.value(QLatin1StringView("source")).toString();
            if (url.scheme() != QLatin1StringView("https") || (source != QLatin1StringView("youtube") && source != QLatin1StringView("rutube")))
                continue;
            QVariantMap item = video.toVariantMap();
            const QUrl cover(video.value(QLatin1StringView("cover")).toString());
            if (cover.scheme() != QLatin1StringView("https"))
                item.insert(QStringLiteral("cover"), QString());
            m_videos.append(item);
            if (m_videos.size() >= 24)
                break;
        }
        emit videosChanged();
    });
}

void SearchModel::setFilter(const QString &filter)
{
    if (filter == m_filter || (filter != QLatin1StringView("all") && filter != QLatin1StringView("rooms")
                               && filter != QLatin1StringView("fandoms") && filter != QLatin1StringView("videos")))
        return;
    m_filter = filter;
    rebuild();
}

void SearchModel::rebuild()
{
    std::vector<Result> results;
    const bool empty = searchText(m_query).isEmpty();
    const bool videosOnly = m_filter == QLatin1StringView("videos");
    if (!empty && !videosOnly && m_rooms && m_filter != QLatin1StringView("fandoms")) {
        // Search all loaded rooms, not only the ones the catalogue filter shows.
        const RoomListModel &rooms = *m_rooms;
        int added = 0;
        for (const RoomRecord &room : rooms.all()) {
            if (added >= perGroup)
                break;
            if (!matchesSearch(m_query, {room.name, room.description}))
                continue;
            results.push_back({QStringLiteral("room"), room.id, room.name,
                               room.description.isEmpty() ? room.format : room.description, initials(room.name),
                               room.art});
            ++added;
        }
    }
    if (!empty && !videosOnly && m_fandoms && m_filter != QLatin1StringView("rooms")) {
        int added = 0;
        for (const auto &fandom : m_fandoms->all()) {
            if (added >= perGroup)
                break;
            if (!matchesSearch(m_query, {fandom.name}))
                continue;
            results.push_back({QStringLiteral("fandom"), fandom.id, fandom.name, fandom.category, fandom.initials,
                               m_fandoms->artOf(fandom.id)});
            ++added;
        }
    }
    beginResetModel();
    m_results = std::move(results);
    endResetModel();
    emit changed();
}

int SearchModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant SearchModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= count())
        return {};
    const Result &result = m_results[static_cast<size_t>(index.row())];
    switch (role) {
    case TypeRole: return result.type;
    case IdRole: return result.id;
    case TitleRole: return result.title;
    case SubtitleRole: return result.subtitle;
    case ArtRole: return result.art;
    case InitialsRole: return result.initials;
    default: return {};
    }
}

QHash<int, QByteArray> SearchModel::roleNames() const
{
    return {{TypeRole, "type"}, {IdRole, "itemId"}, {TitleRole, "title"}, {SubtitleRole, "subtitle"},
            {ArtRole, "art"}, {InitialsRole, "initials"}};
}

} // namespace katsodi
