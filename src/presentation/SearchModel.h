#pragma once
#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <vector>

namespace katsodi {

class ApiClient;
class FandomModel;
class RoomListModel;

/**
 * Quick search (Ctrl+K) over what the app already has: open shared rooms
 * and the bundled fandom catalogue, with the website's matching rules.
 * Results are grouped (rooms first) and limited to 8 per group.
 *
 * Videos: the platforms a room plays (YouTube, Rutube), asked from the API a
 * moment after typing stops (signed-in accounts; two letters or more).
 */
class SearchModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY changed)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY changed) // all | videos | rooms | fandoms
    Q_PROPERTY(int count READ count NOTIFY changed)
    /** [{ source, url, title, author, cover, duration, live }] for the query. */
    Q_PROPERTY(QVariantList videos READ videos NOTIFY videosChanged)
    Q_PROPERTY(bool videosLoading READ videosLoading NOTIFY videosChanged)
    /** True when the last video search failed (offline, not signed in). */
    Q_PROPERTY(bool videosFailed READ videosFailed NOTIFY videosChanged)
public:
    enum Role { TypeRole = Qt::UserRole + 1, IdRole, TitleRole, SubtitleRole, ArtRole, InitialsRole };

    SearchModel(RoomListModel *rooms, FandomModel *fandoms, ApiClient *api, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString query() const { return m_query; }
    QString filter() const { return m_filter; }
    int count() const { return static_cast<int>(m_results.size()); }
    QVariantList videos() const { return m_videos; }
    bool videosLoading() const { return m_videosLoading; }
    bool videosFailed() const { return m_videosFailed; }
    void setQuery(const QString &query);
    void setFilter(const QString &filter);

    static constexpr int perGroup = 8;

signals:
    void changed();
    void videosChanged();

private:
    struct Result {
        QString type, id, title, subtitle, initials;
        QVariant art;
    };
    void rebuild();
    void searchVideos();

    QPointer<RoomListModel> m_rooms;
    QPointer<FandomModel> m_fandoms;
    ApiClient *m_api = nullptr;
    QTimer m_videoTimer;
    QVariantList m_videos;
    QString m_videosFor;
    bool m_videosLoading = false;
    bool m_videosFailed = false;
    quint64 m_videoGeneration = 0;
    QString m_query, m_filter = QStringLiteral("all");
    std::vector<Result> m_results;
};

} // namespace katsodi
