#pragma once
#include <QAbstractListModel>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <vector>

namespace katsodi {

/**
 * The bundled fandom catalogue (150 entries), filtered by category and by
 * the website's search rules. Posters are files next to the executable and
 * are decoded by the view only when a card is on screen.
 */
class FandomModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY filterChanged)
    Q_PROPERTY(int total READ total CONSTANT)
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, CategoryRole, ArtRole, ArtWidthRole, ArtHeightRole, InitialsRole };

    FandomModel(const QUrl &artworkBase, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString category() const { return m_category; }
    QString query() const { return m_query; }
    int total() const { return static_cast<int>(m_all.size()); }
    void setCategory(const QString &category);
    void setQuery(const QString &query);
    Q_INVOKABLE QString nameOf(const QString &id) const;
    /** Artwork path relative to the artwork folder ("fandoms/x.webp"), or "". */
    Q_INVOKABLE QString artOf(const QString &id) const;
    /**
     * The whole catalogue searched by the website's rules, whatever the
     * screen's own category and query: [{ fandomId, name }], at most limit.
     */
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 40) const;
    /**
     * One category of the whole catalogue, whatever the screen's own filter,
     * for the home shelves: [{ fandomId, name, category, art, initials }].
     * An empty category means every fandom; ids in `only` limit it further.
     */
    Q_INVOKABLE QVariantList ofCategory(const QString &category, int limit = 24,
                                        const QStringList &only = {}) const;
    /**
     * One fandom for its page: { id, name, category, art, summary, source,
     * checked } in the given locale, falling back to English. Empty when
     * the id is unknown. The summary is a Wikipedia excerpt (CC BY-SA).
     */
    Q_INVOKABLE QVariantMap info(const QString &id, const QString &locale) const;

    bool load(const QByteArray &json);

signals:
    void filterChanged();

public:
    struct Fandom {
        QString id, name, category, art, initials;
        QString summaryRu, summaryEn, sourceRu, sourceEn, checked;
        int width = 0, height = 0;
    };
    const std::vector<Fandom> &all() const { return m_all; }

private:
    void refilter();
    std::vector<Fandom> m_all;
    std::vector<int> m_visible;
    QUrl m_artworkBase;
    QString m_category, m_query;
};

} // namespace katsodi
