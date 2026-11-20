#pragma once
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>

namespace katsodi {

class ApiClient;

/**
 * Chat images for QML ("image://chat/<messageId>"): fetched from
 * /api/native/v1/chat-images/<id> with the account's token (an Image element
 * cannot send one), decoded off the GUI thread and kept in a small memory
 * cache, never on disk. A message the viewer may no longer see fails to load.
 */
class ChatImageProvider : public QQuickAsyncImageProvider {
public:
    explicit ChatImageProvider(ApiClient *api);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    /** A message id is a UUID; anything else is refused before any request. */
    static bool validId(const QString &id);

private:
    friend class ChatImageResponse;
    ApiClient *m_api;
    QMutex m_mutex;
    QCache<QString, QImage> m_cache; // by message id, cost in KiB
};

} // namespace katsodi
