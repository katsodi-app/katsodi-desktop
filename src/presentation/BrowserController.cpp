#include "presentation/BrowserController.h"

#include <QCoreApplication>
#include <QThreadPool>

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>

namespace katsodi {
namespace {
// Frames are base64 JPEG lines; a 1080p frame stays well below this.
constexpr qsizetype maxLine = 6 * 1024 * 1024;
} // namespace

BrowserController::BrowserController(QUrl origin, QString helperPath, QObject *parent)
    : QObject(parent), m_origin(std::move(origin)), m_helperPath(std::move(helperPath))
{
}

BrowserController::~BrowserController()
{
    if (!m_helper)
        return;
    // Synchronous stop: the finished handler (which clears m_helper) must
    // not run in the middle of it.
    QProcess *helper = std::exchange(m_helper, nullptr);
    disconnect(helper, nullptr, this, nullptr);
    helper->closeWriteChannel();
    if (!helper->waitForFinished(2000))
        helper->kill();
    helper->waitForFinished(1000);
    delete helper;
}

bool BrowserController::start(QWindow *window, const QString &url, QSize box, int fps)
{
    if (m_helper || !available() || !window)
        return false;
    m_window = window;
    m_errorKey.clear();
    m_helper = new QProcess(this);
    m_helper->setProgram(m_helperPath);
    m_helper->setArguments({QStringLiteral("--mode"), QStringLiteral("browser"), QStringLiteral("--origin"),
                            m_origin.toString(QUrl::RemovePath | QUrl::StripTrailingSlash), QStringLiteral("--parent"),
                            QString::number(quintptr(window->winId()))});
    m_helper->setProcessChannelMode(QProcess::SeparateChannels);
    m_helper->setStandardErrorFile(QProcess::nullDevice());
    connect(m_helper, &QProcess::readyReadStandardOutput, this, &BrowserController::readEvents);
    // Commands sent before the process runs are kept and written once it does.
    connect(m_helper, &QProcess::started, this, [this] {
        for (const QByteArray &line : std::exchange(m_pending, {}))
            m_helper->write(line);
    });
    connect(m_helper, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        const bool expected = m_helper->property("stopping").toBool();
        m_helper->deleteLater();
        m_helper = nullptr;
        m_buffer.clear();
        m_tabs.clear();
        emit tabsChanged();
        m_pending.clear();
        m_browserProcess = 0;
        m_sentGeometry = {};
        m_sentVisible = false;
        if (!expected) {
            if (m_errorKey != QLatin1StringView("linuxBrowserTooSlow"))
                m_errorKey = QStringLiteral("browserFailed");
            emit failed();
        }
        emit changed();
    });
    m_helper->start();
    m_viewport = box;
    m_lines = box.height();
    m_fps = fps;
    send({{"op", "screencast"}, {"fps", fps}, {"maxWidth", box.width()}, {"maxHeight", box.height()}, {"fixed", true}});
    send({{"op", "navigate"}, {"url", url}});
    pushGeometry();
    emit changed();
    return true;
}

void BrowserController::stop()
{
    if (!m_helper)
        return;
    m_helper->setProperty("stopping", true);
    m_helper->closeWriteChannel();
    QPointer<QProcess> helper = m_helper;
    QTimer::singleShot(3000, this, [helper] {
        if (helper && helper->state() != QProcess::NotRunning)
            helper->kill();
    });
    m_url.clear();
    m_title.clear();
    m_canBack = m_canForward = false;
    emit navigated();
}

void BrowserController::input(const QJsonObject &event) { send({{"op", "input"}, {"type", event.value("type")},
                                                                {"action", event.value("action")}, {"x", event.value("x")},
                                                                {"y", event.value("y")}, {"button", event.value("button")},
                                                                {"clicks", event.value("clicks")}, {"dx", event.value("dx")},
                                                                {"dy", event.value("dy")}, {"key", event.value("key")},
                                                                {"code", event.value("code")}, {"vk", event.value("vk")},
                                                                {"modifiers", event.value("modifiers")},
                                                                {"text", event.value("text")}}); }

QString BrowserController::resolve(const QString &text)
{
    // Google is the shared browser's home page and search: an empty
    // address opens it, and words that are not an address search it.
    const QString value = text.trimmed();
    if (value.isEmpty())
        return QStringLiteral("https://www.google.com/");
    const bool address = value.contains(QLatin1StringView("://"))
                         || (!value.contains(QRegularExpression(QStringLiteral("\\s")))
                             && (value.contains(u'.') || value.startsWith(QLatin1StringView("localhost"))));
    if (address)
        return value;
    return QStringLiteral("https://www.google.com/search?q=") + QString::fromLatin1(QUrl::toPercentEncoding(value));
}

QSize BrowserController::viewportFor(qreal width, qreal height, int lines)
{
    if (width <= 0 || height <= 0 || lines <= 0)
        return {};
    const qreal aspect = std::clamp(width / height, 1.25, 21.0 / 9.0);
    int h = lines, w = int(std::lround(h * aspect / 2)) * 2;
    if (w > 1920) {
        w = 1920;
        h = int(std::lround(w / aspect / 2)) * 2;
    }
    return {w, h};
}

void BrowserController::fitViewport(qreal width, qreal height)
{
    const QSize wanted = viewportFor(width, height, m_lines);
    if (!m_helper || wanted.isEmpty())
        return;
    m_wantedViewport = wanted;
    if (!m_viewportTimer) {
        m_viewportTimer = new QTimer(this);
        m_viewportTimer->setSingleShot(true);
        m_viewportTimer->setInterval(700);
        connect(m_viewportTimer, &QTimer::timeout, this, [this] {
            const QSize next = m_wantedViewport;
            // Small changes are not worth a new picture size for everyone.
            if (!m_helper || next.isEmpty()
                || (std::abs(next.width() - m_viewport.width()) < 24 && std::abs(next.height() - m_viewport.height()) < 24))
                return;
            m_viewport = next;
            send({{"op", "screencast"}, {"fps", m_fps}, {"maxWidth", next.width()}, {"maxHeight", next.height()}, {"fixed", true}});
            emit viewportChanged(next);
        });
    }
    m_viewportTimer->start();
}

void BrowserController::navigate(const QString &url)
{
    if (url.size() <= 2048)
        send({{"op", "navigate"}, {"url", resolve(url)}});
}
void BrowserController::back() { send({{"op", "back"}}); }
void BrowserController::forward() { send({{"op", "forward"}}); }
void BrowserController::reload() { send({{"op", "reload"}}); }
void BrowserController::newTab(const QString &url)
{
    if (url.size() <= 2048)
        send({{"op", "newTab"}, {"url", resolve(url)}});
}
void BrowserController::selectTab(int id) { send({{"op", "selectTab"}, {"id", id}}); }
void BrowserController::closeTab(int id) { send({{"op", "closeTab"}, {"id", id}}); }

void BrowserController::setObscured(bool value)
{
    if (value == m_obscured)
        return;
    m_obscured = value;
    emit changed();
    pushGeometry();
}

void BrowserController::setSurface(QWindow *window, qreal x, qreal y, qreal width, qreal height, bool visible)
{
    const QRect rect(qRound(x), qRound(y), qRound(width), qRound(height));
    if (window == m_window && rect == m_surface && visible == m_surfaceVisible)
        return;
    m_surface = rect;
    m_surfaceVisible = visible && rect.width() > 0 && rect.height() > 0;
    pushGeometry();
}

void BrowserController::pushGeometry()
{
    if (!m_helper)
        return;
    const bool show = m_surfaceVisible && !m_obscured;
    if (show && m_surface != m_sentGeometry) {
        m_sentGeometry = m_surface;
        send({{"op", "geometry"}, {"x", m_surface.x()}, {"y", m_surface.y()}, {"w", m_surface.width()},
              {"h", m_surface.height()}, {"dpr", m_window ? m_window->devicePixelRatio() : 0.0}});
    }
    if (show != m_sentVisible) {
        m_sentVisible = show;
        // Hidden only from the host: the page keeps painting for the others.
        send({{"op", "visible"}, {"value", show}});
    }
}

void BrowserController::send(const QJsonObject &command)
{
    if (!m_helper)
        return;
    const QByteArray line = QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n';
    if (m_helper->state() == QProcess::Running)
        m_helper->write(line);
    else if (m_helper->state() == QProcess::Starting && m_pending.size() < 64)
        m_pending.append(line);
}

void BrowserController::decode(QByteArray base64)
{
    auto decoder = m_decoder;
    {
        QMutexLocker lock(&decoder->mutex);
        decoder->jpeg = std::move(base64); // replaces a frame not decoded yet
        if (decoder->running)
            return;
        decoder->running = true;
    }
    QPointer<BrowserController> self(this);
    QThreadPool::globalInstance()->start([decoder, self] {
        for (;;) {
            QByteArray next;
            {
                QMutexLocker lock(&decoder->mutex);
                if (decoder->jpeg.isEmpty()) {
                    decoder->running = false;
                    return;
                }
                next = std::exchange(decoder->jpeg, QByteArray());
            }
            const QImage image = QImage::fromData(QByteArray::fromBase64(next), "JPEG");
            if (image.isNull())
                continue;
            QMetaObject::invokeMethod(qApp, [self, image] {
                if (self)
                    emit self->frame(image);
            }, Qt::QueuedConnection);
        }
    });
}

void BrowserController::readEvents()
{
    m_buffer += m_helper->readAllStandardOutput();
    qsizetype end;
    while ((end = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(end);
        m_buffer.remove(0, end + 1);
        if (line.size() > maxLine)
            continue;
        // Frames are most of the traffic: the helper writes them in this exact
        // shape, so the base64 is taken as is, without parsing 0.3 MB of JSON.
        static const QByteArray frameHead = R"({"ev":"frame","jpeg":")";
        if (line.startsWith(frameHead) && line.endsWith("\"}")) {
            decode(line.mid(frameHead.size(), line.size() - frameHead.size() - 2));
            continue;
        }
        const QJsonObject event = QJsonDocument::fromJson(line).object();
        const QString kind = event.value(QLatin1StringView("ev")).toString();
        if (kind == QLatin1StringView("frame")) {
            decode(event.value(QLatin1StringView("jpeg")).toString().toLatin1());
        } else if (kind == QLatin1StringView("tabs")) {
            m_tabs.clear();
            for (const QJsonValue &value : event.value(QLatin1StringView("tabs")).toArray()) {
                const QJsonObject tab = value.toObject();
                m_tabs.append(QVariantMap{{QStringLiteral("id"), tab.value(QLatin1StringView("id")).toInt()},
                                          {QStringLiteral("title"), tab.value(QLatin1StringView("title")).toString().left(200)},
                                          {QStringLiteral("url"), tab.value(QLatin1StringView("url")).toString().left(2048)},
                                          {QStringLiteral("active"), tab.value(QLatin1StringView("active")).toBool()}});
                if (m_tabs.size() >= 8)
                    break;
            }
            emit tabsChanged();
        } else if (kind == QLatin1StringView("nav")) {
            m_url = event.value(QLatin1StringView("url")).toString().left(2048);
            m_title = event.value(QLatin1StringView("title")).toString().left(200);
            m_canBack = event.value(QLatin1StringView("canBack")).toBool();
            m_canForward = event.value(QLatin1StringView("canForward")).toBool();
            emit navigated();
        } else if (kind == QLatin1StringView("process")) {
            m_browserProcess = quint32(event.value(QLatin1StringView("pid")).toInteger());
        } else if (kind == QLatin1StringView("error")) {
            // Linux's host measures its first frames (A-7): too slow to host.
            m_errorKey = event.value(QLatin1StringView("code")).toString() == QLatin1StringView("tooSlow")
                             ? QStringLiteral("linuxBrowserTooSlow")
                             : QStringLiteral("browserFailed");
            emit changed();
        }
    }
    if (m_buffer.size() > maxLine)
        m_buffer.clear();
}

} // namespace katsodi
