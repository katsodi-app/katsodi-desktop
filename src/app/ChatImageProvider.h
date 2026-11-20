#pragma once
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>

namespace katsodi {

class ApiClient;

/**
 * Private pictures for QML, fetched with the account's token (an Image
 * element cannot send one), decoded off the GUI thread and kept in a small
 * memory cache, never on disk:
 * - "image://chat/<messageId>": /api/native/v1/chat-images/<id>;
 * - "image://profile/<userId>/<avatar|banner>?v=<version>":
 *   /api/native/v1/profile-media/<userId>/<kind> (the version only keys the cache).
 * A picture the viewer may no longer see fails to load.
 */
class ChatImageProvider : public QQuickAsyncImageProvider {
public:
    enum class Kind { Chat, Profile };
    explicit ChatImageProvider(ApiClient *api, Kind kind = Kind::Chat);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    /** A message id is a UUID; anything else is refused before any request. */
    static bool validId(const QString &id);
    /** The API path for an image id of this kind, or empty when it is not valid. */
    static QString pathFor(Kind kind, const QString &id);
    /** The middle square of a picture inside a circle (transparent around). */
    static QImage round(const QImage &image);

private:
    friend class ChatImageResponse;
    ApiClient *m_api;
    Kind m_kind;
    QMutex m_mutex;
    QCache<QString, QImage> m_cache; // by message id, cost in KiB
};

} // namespace katsodi
