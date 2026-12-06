#pragma once
#include "domain/Records.h"

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <vector>

namespace katsodi {

/**
 * The room's message window, oldest first. Updates are applied as precise
 * row insertions and removals, so the view keeps its scroll position and
 * delegates for unchanged messages are not rebuilt.
 *
 * Full snapshot: the window is replaced (rows matched by id).
 * Delta snapshot: `ids` is the current window; rows not in it are removed
 * (deleted or scrolled out) and `fresh` rows are inserted in order.
 */
class ChatModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, SenderRole, AuthorRole, BodyRole, KindRole, StickerRole, TimeRole, GroupedRole, OwnRole, ImageWidthRole, ImageHeightRole, BotRole,
                ReplyToRole, ReplyAuthorRole, ReplyKindRole, ReplyTextRole, HasAvatarRole, AvatarVersionRole };

    explicit ChatModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_rows.size()); }
    /**
     * The newest message the server has confirmed: the cursor for the next
     * delta (`?after=`). Pending rows carry a local id the server would refuse.
     */
    QString lastId() const;

    void setViewer(const QString &userId) { m_viewer = userId; }
    void setNames(QHash<QString, QString> names);
    /** Senders who are Katsodi bots: their messages carry the bot mark. */
    void setBots(QSet<QString> bots);
    /** People with a profile picture: id -> its version (the cache key). */
    void setAvatars(QHash<QString, QString> avatars);
    /** The server's messages carry reply_to: replies can be sent (migration 3000). */
    bool repliesKnown() const;
    void replaceAll(std::vector<MessageRecord> messages);
    void applyDelta(const QStringList &ids, std::vector<MessageRecord> fresh);
    void clear();
    /**
     * A message being sent, shown at the end at once (id "pending:<n>"). It
     * stays until a snapshot holds the server's copy (same sender and text),
     * or until dropPending() (the server refused it).
     */
    void addPending(const MessageRecord &message);
    void dropPending(const QString &id);

signals:
    void countChanged();

private:
    void syncTo(const std::vector<MessageRecord> &target);
    /** The target plus the pending messages the server has not returned yet. */
    std::vector<MessageRecord> withPending(std::vector<MessageRecord> target);
    std::vector<MessageRecord> m_rows;
    std::vector<MessageRecord> m_pending;
    QHash<QString, QString> m_names;
    QSet<QString> m_bots;
    QHash<QString, QString> m_avatars;
    QString m_viewer;
};

} // namespace katsodi
