#include "app/ChatImageProvider.h"

#include "infrastructure/api/ApiClient.h"

#include <QCoreApplication>
#include <QPointer>
#include <QQuickTextureFactory>
#include <QRegularExpression>
#include <QThreadPool>

namespace katsodi {

class ChatImageResponse : public QQuickImageResponse {
public:
    ChatImageResponse(ChatImageProvider *provider, const QString &id, QSize size)
        : m_provider(provider), m_id(id), m_size(size)
    {
        {
            QMutexLocker lock(&provider->m_mutex);
            if (const QImage *cached = provider->m_cache.object(id)) {
                finishWith(*cached);
                return;
            }
        }
        // The client lives on the GUI thread: the request starts there.
        QPointer<ChatImageResponse> self(this);
        QMetaObject::invokeMethod(qApp, [self, provider, id] {
            if (!self)
                return;
            provider->m_api->getBytes(QStringLiteral("/api/native/v1/chat-images/%1").arg(id), self,
                                      [self, provider, id](const QByteArray &data, const ApiError *error) {
                if (!self)
                    return;
                if (error) {
                    self->m_error = QStringLiteral("unavailable");
                    emit self->finished();
                    return;
                }
                // Decoding a large WebP is slow: not on the GUI thread.
                QThreadPool::globalInstance()->start([self, provider, id, data] {
                    QImage image = QImage::fromData(data);
                    if (!self)
                        return;
                    if (image.isNull()) {
                        self->m_error = QStringLiteral("undecodable");
                        emit self->finished();
                        return;
                    }
                    {
                        QMutexLocker lock(&provider->m_mutex);
                        provider->m_cache.insert(id, new QImage(image), int(image.sizeInBytes() / 1024) + 1);
                    }
                    self->finishWith(image);
                });
            });
        }, Qt::QueuedConnection);
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }

private:
    void finishWith(const QImage &image)
    {
        m_image = m_size.isValid() && !m_size.isEmpty() && (image.width() > m_size.width() || image.height() > m_size.height())
                      ? image.scaled(m_size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                      : image;
        emit finished();
    }

    ChatImageProvider *m_provider;
    QString m_id;
    QSize m_size;
    QImage m_image;
    QString m_error;
};

ChatImageProvider::ChatImageProvider(ApiClient *api) : m_api(api)
{
    m_cache.setMaxCost(64 * 1024); // about 64 MiB of decoded pictures
}

bool ChatImageProvider::validId(const QString &id)
{
    static const QRegularExpression uuid(QStringLiteral("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"));
    return uuid.match(id).hasMatch();
}

QQuickImageResponse *ChatImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    const QString messageId = id.section(u'?', 0, 0).toLower();
    if (!validId(messageId)) {
        auto *failed = new ChatImageResponse(this, QString(), requestedSize);
        return failed;
    }
    return new ChatImageResponse(this, messageId, requestedSize);
}

} // namespace katsodi
