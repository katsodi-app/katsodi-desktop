#include "presentation/ChatModel.h"

#include <QSet>

#include <algorithm>

namespace katsodi {

ChatModel::ChatModel(QObject *parent) : QAbstractListModel(parent) {}

int ChatModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant ChatModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= static_cast<int>(m_rows.size()))
        return {};
    const size_t row = static_cast<size_t>(index.row());
    const MessageRecord &message = m_rows[row];
    switch (role) {
    case IdRole: return message.id;
    case SenderRole: return message.senderId;
    case AuthorRole: return m_names.value(message.senderId, QStringLiteral("Katsodi"));
    case BodyRole: return message.body;
    case KindRole: return message.kind;
    case StickerRole: return message.stickerId;
    case TimeRole: return message.createdAt.toLocalTime();
    case GroupedRole:
        // Same author within five minutes: shown without a repeated header.
        return row > 0 && m_rows[row - 1].senderId == message.senderId
               && m_rows[row - 1].createdAt.secsTo(message.createdAt) < 300;
    case OwnRole: return !m_viewer.isEmpty() && message.senderId == m_viewer;
    case ImageWidthRole: return message.imageWidth;
    case ImageHeightRole: return message.imageHeight;
    case BotRole: return m_bots.contains(message.senderId);
    case HasAvatarRole: return m_avatars.contains(message.senderId);
    case AvatarVersionRole: return m_avatars.value(message.senderId);
    case ReplyToRole: return message.replyTo;
    case ReplyAuthorRole:
    case ReplyKindRole:
    case ReplyTextRole: {
        if (message.replyTo.isEmpty())
            return QString();
        // The answered message, if it is still in the window ("" otherwise:
        // shown as deleted or out of sight).
        const auto found = std::find_if(m_rows.begin(), m_rows.end(),
                                        [&message](const MessageRecord &m) { return m.id == message.replyTo; });
        if (found == m_rows.end())
            return QString();
        if (role == ReplyAuthorRole)
            return m_names.value(found->senderId, QStringLiteral("Katsodi"));
        if (role == ReplyKindRole)
            return found->kind;
        return found->kind == QLatin1StringView("text") ? found->body.left(140) : QString();
    }
    default: return {};
    }
}

QHash<int, QByteArray> ChatModel::roleNames() const
{
    return {{IdRole, "messageId"}, {SenderRole, "senderId"}, {AuthorRole, "author"},
            {BodyRole, "body"}, {KindRole, "kind"}, {StickerRole, "stickerId"},
            {TimeRole, "time"}, {GroupedRole, "grouped"}, {OwnRole, "own"},
            {ImageWidthRole, "imageWidth"}, {ImageHeightRole, "imageHeight"}, {BotRole, "bot"},
            {ReplyToRole, "replyTo"}, {ReplyAuthorRole, "replyAuthor"}, {ReplyKindRole, "replyKind"},
            {ReplyTextRole, "replyText"}, {HasAvatarRole, "hasAvatar"}, {AvatarVersionRole, "avatarVersion"}};
}

void ChatModel::setNames(QHash<QString, QString> names)
{
    if (names == m_names)
        return;
    m_names = std::move(names);
    if (!m_rows.empty())
        emit dataChanged(index(0), index(count() - 1), {AuthorRole});
}

void ChatModel::setBots(QSet<QString> bots)
{
    if (bots == m_bots)
        return;
    m_bots = std::move(bots);
    if (!m_rows.empty())
        emit dataChanged(index(0), index(count() - 1), {BotRole});
}

void ChatModel::setAvatars(QHash<QString, QString> avatars)
{
    if (avatars == m_avatars)
        return;
    m_avatars = std::move(avatars);
    if (!m_rows.empty())
        emit dataChanged(index(0), index(count() - 1), {HasAvatarRole, AvatarVersionRole});
}

bool ChatModel::repliesKnown() const
{
    return std::any_of(m_rows.begin(), m_rows.end(), [](const MessageRecord &m) { return m.replyKnown; });
}

void ChatModel::clear()
{
    if (m_rows.empty())
        return;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    emit countChanged();
}

void ChatModel::replaceAll(std::vector<MessageRecord> messages)
{
    syncTo(withPending(std::move(messages)));
}

std::vector<MessageRecord> ChatModel::withPending(std::vector<MessageRecord> target)
{
    // A pending message is done once the snapshot holds the server's copy:
    // the same sender and text, not older than the moment it was sent.
    std::vector<MessageRecord> waiting;
    for (const MessageRecord &pending : m_pending) {
        bool arrived = false;
        for (const MessageRecord &row : target)
            if (row.senderId == pending.senderId && row.body == pending.body
                && row.createdAt.msecsTo(pending.createdAt) < 5000) {
                arrived = true;
                break;
            }
        if (!arrived) {
            waiting.push_back(pending);
            target.push_back(pending);
        }
    }
    m_pending = std::move(waiting);
    return target;
}

QString ChatModel::lastId() const
{
    for (auto row = m_rows.rbegin(); row != m_rows.rend(); ++row) {
        const QString &id = row->id;
        if (std::none_of(m_pending.begin(), m_pending.end(),
                         [&id](const MessageRecord &m) { return m.id == id; }))
            return id;
    }
    return {};
}

void ChatModel::addPending(const MessageRecord &message)
{
    m_pending.push_back(message);
    std::vector<MessageRecord> target = m_rows;
    target.push_back(message);
    syncTo(target);
}

void ChatModel::dropPending(const QString &id)
{
    std::erase_if(m_pending, [&id](const MessageRecord &m) { return m.id == id; });
    std::vector<MessageRecord> target;
    for (const MessageRecord &row : m_rows)
        if (row.id != id)
            target.push_back(row);
    syncTo(target);
}

void ChatModel::applyDelta(const QStringList &ids, std::vector<MessageRecord> fresh)
{
    QHash<QString, const MessageRecord *> known;
    for (const MessageRecord &row : m_rows)
        known.insert(row.id, &row);
    QHash<QString, MessageRecord *> incoming;
    for (MessageRecord &row : fresh)
        incoming.insert(row.id, &row);
    std::vector<MessageRecord> target;
    target.reserve(static_cast<size_t>(ids.size()));
    for (const QString &id : ids) {
        if (auto *row = incoming.value(id))
            target.push_back(*row);
        else if (auto *row2 = known.value(id))
            target.push_back(*row2);
        // An id neither known nor sent is skipped; the next full snapshot fills it.
    }
    syncTo(withPending(std::move(target)));
}

void ChatModel::syncTo(const std::vector<MessageRecord> &target)
{
    QSet<QString> wanted;
    for (const MessageRecord &row : target)
        wanted.insert(row.id);
    // 1. Remove rows that left the window, from the end to keep indices valid.
    for (int i = count() - 1; i >= 0; --i) {
        if (!wanted.contains(m_rows[static_cast<size_t>(i)].id)) {
            beginRemoveRows({}, i, i);
            m_rows.erase(m_rows.begin() + i);
            endRemoveRows();
        }
    }
    // 2. Walk the target order, inserting rows that are new at their place.
    for (size_t i = 0; i < target.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].id == target[i].id)
            continue;
        // Row exists later (order changed): move by removal + insertion.
        for (size_t j = i + 1; j < m_rows.size(); ++j)
            if (m_rows[j].id == target[i].id) {
                beginRemoveRows({}, static_cast<int>(j), static_cast<int>(j));
                m_rows.erase(m_rows.begin() + static_cast<qsizetype>(j));
                endRemoveRows();
                break;
            }
        beginInsertRows({}, static_cast<int>(i), static_cast<int>(i));
        m_rows.insert(m_rows.begin() + static_cast<qsizetype>(i), target[i]);
        endInsertRows();
    }
    // Grouping of the row after an insertion can change, and so can a
    // reply's quote (its message arrived or left the window).
    if (!m_rows.empty())
        emit dataChanged(index(0), index(count() - 1),
                         {GroupedRole, OwnRole, ReplyAuthorRole, ReplyKindRole, ReplyTextRole});
    emit countChanged();
}

} // namespace katsodi
