#include "app/ChatImageProvider.h"

#include "infrastructure/api/ApiClient.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QQuickTextureFactory>
#include <QRegularExpression>
#include <QThreadPool>

namespace katsodi {

class ChatImageResponse : public QQuickImageResponse {
public:
    ChatImageResponse(ChatImageProvider *provider, const QString &id, const QString &path, QSize size)
        : m_provider(provider), m_id(id), m_size(size)
    {
        if (path.isEmpty()) {
            m_error = QStringLiteral("invalid");
            QMetaObject::invokeMethod(this, [this] { emit finished(); }, Qt::QueuedConnection);
            return;
        }
        {
            QMutexLocker lock(&provider->m_mutex);
            if (const QImage *cached = provider->m_cache.object(id)) {
                finishWith(*cached);
                return;
            }
        }
        // The client lives on the GUI thread: the request starts there.
        QPointer<ChatImageResponse> self(this);
        QMetaObject::invokeMethod(qApp, [self, provider, id, path] {
            if (!self)
                return;
            provider->m_api->getBytes(path, self,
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
        // Avatars are round everywhere: the circle is part of the picture.
        if (m_id.section(u'?', 0, 0).endsWith(QLatin1StringView("/avatar")))
            m_image = ChatImageProvider::round(m_image);
        emit finished();
    }

    ChatImageProvider *m_provider;
    QString m_id;
    QSize m_size;
    QImage m_image;
    QString m_error;
};

ChatImageProvider::ChatImageProvider(ApiClient *api, Kind kind) : m_api(api), m_kind(kind)
{
    m_cache.setMaxCost(64 * 1024); // about 64 MiB of decoded pictures
}

QImage ChatImageProvider::round(const QImage &image)
{
    const int side = std::min(image.width(), image.height());
    if (side <= 0)
        return image;
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(QRectF(0, 0, side, side));
    painter.setClipPath(circle);
    painter.drawImage(QRect(0, 0, side, side), image,
                      QRect((image.width() - side) / 2, (image.height() - side) / 2, side, side));
    return out;
}

bool ChatImageProvider::validId(const QString &id)
{
    static const QRegularExpression uuid(QStringLiteral("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"));
    return uuid.match(id).hasMatch();
}

QString ChatImageProvider::pathFor(Kind kind, const QString &id)
{
    const QString bare = id.section(u'?', 0, 0).toLower();
    if (kind == Kind::Chat)
        return validId(bare) ? QStringLiteral("/api/native/v1/chat-images/%1").arg(bare) : QString();
    const QString user = bare.section(u'/', 0, 0), media = bare.section(u'/', 1, 1);
    if (!validId(user) || bare.count(u'/') != 1
        || (media != QLatin1StringView("avatar") && media != QLatin1StringView("banner")))
        return {};
    return QStringLiteral("/api/native/v1/profile-media/%1/%2").arg(user, media);
}

QQuickImageResponse *ChatImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    // The cache key keeps the version, so a new avatar is fetched again.
    return new ChatImageResponse(this, id.toLower(), pathFor(m_kind, id), requestedSize);
}

} // namespace katsodi
