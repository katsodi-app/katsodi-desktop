#include "presentation/ScreenController.h"

#include "domain/Text.h"
#include "infrastructure/api/ApiClient.h"
#include "presentation/Preferences.h"
#include "presentation/BrowserController.h"
#include "domain/Annotations.h"
#include "presentation/RoomController.h"

#include "platform/ShareSources.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QUrl>
#include <QPainter>
#include <QVideoFrame>
#include <QWindow>
#include <thread>

namespace katsodi {
namespace {

bool running(const QString &status)
{
    return status == QLatin1StringView("live") || status == QLatin1StringView("paused");
}

} // namespace

ScreenController::ScreenController(ApiClient *api, RoomController *room, Preferences *preferences,
                                   ScreenEngine *engine, BrowserController *browser, QObject *parent)
    : QObject(parent), m_api(api), m_room(room), m_preferences(preferences), m_engine(engine), m_browser(browser)
{
    m_clock.start();
    m_announce.setInterval(5000); // late joiners learn who may control
    connect(&m_announce, &QTimer::timeout, this, &ScreenController::announceControl);
    connect(m_engine, &ScreenEngine::dataReceived, this, &ScreenController::onData);
    // Someone who joins the share gets the current drawing from the presenter.
    connect(m_engine, &ScreenEngine::participantJoined, this, [this](const QString &identity) {
        if (!m_sharing || m_marks.isEmpty())
            return;
        const QJsonObject snapshot{{QStringLiteral("t"), QStringLiteral("snapshot")}, {QStringLiteral("marks"), m_marks}};
        m_engine->publishData(QJsonDocument(snapshot).toJson(QJsonDocument::Compact), true, identity, QStringLiteral("demo"));
    });
    connect(m_engine, &ScreenEngine::remoteAudioChanged, this, [this](bool present) {
        m_remoteAudio = present;
        emit audioChanged();
    });
    connect(&m_audio, &ProcessAudio::failed, this, [this] {
        m_engine->stopAudio();
        m_audioState = QStringLiteral("unavailable");
        emit audioChanged();
    });
    if (m_browser) {
        connect(m_browser, &BrowserController::frame, this, [this](const QImage &image) {
            if (!m_browserSession || !m_sharing)
                return;
            // The browser may produce frames faster than the published rate;
            // the extra ones would only choke the encoder.
            const qint64 interval = 1000 / effectiveFramesPerSecond() - 3;
            if (m_sinceBrowserFrame.isValid() && m_sinceBrowserFrame.elapsed() < interval)
                return;
            m_sinceBrowserFrame.start();
            // Viewers first; then the host sees the same picture (the page
            // renders off screen at a fixed size) at the full rate: it is the
            // host's only view of the browser they are driving.
            pushImage(image);
            if (m_previewSink)
                m_previewSink->setVideoFrame(QVideoFrame(image));
        });
        connect(m_browser, &BrowserController::viewportChanged, this, [this](QSize) {
            if (m_browserSession && m_publishStarted) {
                m_republishing = true;
                m_engine->stopPublishing();
                m_publishStarted = false; // the next frame publishes in the new shape
            }
        });
        connect(m_browser, &BrowserController::failed, this, [this] {
            if (m_browserSession)
                stopSharing();
        });
    }
    m_quality = m_preferences->lowResources() ? 720 : 1080;
    m_beat.setInterval(20000);
    connect(&m_beat, &QTimer::timeout, this, &ScreenController::beat);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &ScreenController::connectDemo);

    connect(m_room, &RoomController::stateChanged, this, &ScreenController::roomChanged);
    connect(m_room, &RoomController::roomChanged, this, &ScreenController::roomChanged);

    connect(m_engine, &ScreenEngine::connected, this, [this](quint64 generation) {
        if (generation != m_generation)
            return;
        m_connected = generation;
        m_retries = 0;
        setState(QStringLiteral("connected"));
    });
    connect(m_engine, &ScreenEngine::connectFailed, this, [this](quint64 generation) {
        if (generation != m_generation)
            return;
        setState(QStringLiteral("error"), QStringLiteral("screenUnavailable"));
    });
    connect(m_engine, &ScreenEngine::ended, this, [this](quint64 generation, ScreenEngine::Ended reason) {
        if (generation != m_generation)
            return;
        m_connected = 0;
        stopCapture();
        // An unexplained drop is retried with a fresh token (2, 5, 10 s).
        if (reason == ScreenEngine::Ended::Network && m_retries < 3) {
            static constexpr int delays[] = {2000, 5000, 10000};
            m_retry.start(delays[m_retries++]);
            setState(QStringLiteral("connecting"));
            return;
        }
        setState(QStringLiteral("off"));
    });
    connect(m_engine, &ScreenEngine::remoteScreenNamed, this, [this](const QString &name) {
        m_remoteTrack = name;
        emit pictureChanged();
    });
    connect(m_engine, &ScreenEngine::remoteScreenChanged, this, [this](bool present, QSize size) {
        if (present != m_remote && !m_sharing)
            resetPicture();
        m_remote = present;
        if (present && size.height() > 0)
            m_remoteAspect = qreal(size.width()) / size.height();
        emit changed();
    });
    connect(m_engine, &ScreenEngine::publishingChanged, this, [this](bool publishing) {
        // A new page shape republishes on purpose: that is not the end of sharing.
        if (!publishing && m_republishing) {
            m_republishing = false;
            return;
        }
        if (!publishing && m_sharing)
            stopCapture();
    });
    connect(m_engine, &ScreenEngine::publishFailed, this, [this]() {
        stopCapture();
        setState(m_state, QStringLiteral("screenShareFailed"));
    });

    m_capture.setVideoSink(&m_captureSink);
    connect(&m_captureSink, &QVideoSink::videoFrameChanged, this, &ScreenController::onFrame);
    connect(&m_screenCapture, &QScreenCapture::errorOccurred, this, [this](QScreenCapture::Error, const QString &) {
        if (m_sharing) {
            stopSharing();
            setState(m_state, QStringLiteral("screenCaptureFailed"));
        }
    });
    // A shared window that closes ends the presentation.
    connect(&m_windowCapture, &QWindowCapture::errorOccurred, this, [this](QWindowCapture::Error, const QString &) {
        if (m_sharing) {
            stopSharing();
            setState(m_state, QStringLiteral("screenCaptureFailed"));
        }
    });
}

ScreenController::~ScreenController() { shutdown(); }

QSize ScreenController::publishedSize(QSize captured, int boxHeight)
{
    if (captured.width() <= 0 || captured.height() <= 0)
        return {};
    // 720 lines may be as wide as 21:9 (a wide stage or window keeps its lines).
    const QSize box = boxHeight >= 1080 ? QSize(1920, 1080) : QSize(1680, 720);
    QSize size = captured.width() > box.width() || captured.height() > box.height()
                     ? captured.scaled(box, Qt::KeepAspectRatio)
                     : captured;
    // WebRTC crops to multiples of 4 (measured: 822 arrived as 820), so
    // publish aligned sizes and receive exactly what was sent.
    size.setWidth(qMax(4, size.width() & ~3));
    size.setHeight(qMax(4, size.height() & ~3));
    return size;
}

int ScreenController::bitrateFor(int boxHeight, int framesPerSecond)
{
    // The top layer's ceiling: room for moving pictures, yet within what a
    // home connection carries (8 Mbps made viewers on the website skip
    // frames for seconds). Smooth tracks add lower layers for slower viewers.
    const bool hd = boxHeight >= 1080, smooth = framesPerSecond >= 30;
    return hd ? (smooth ? 5'000'000 : 3'000'000) : (smooth ? 3'000'000 : 2'000'000);
}

int ScreenController::effectiveFramesPerSecond() const
{
    // The shared browser is for watching together: 30 frames a second,
    // 15 in the low-resource mode.
    if (m_browserSession)
        return m_preferences->browserFramesPerSecond();
    return m_framesPerSecond;
}

int ScreenController::effectiveQuality() const
{
    // The shared browser renders and sends 720p unless the host picks
    // 1080p: at 1080p the page, its screencast and the encoder took about
    // half of a laptop (measured 55% of 8 cores against 35% at 720p).
    if (m_browserSession)
        return m_preferences->browserQuality();
    return m_quality;
}

void ScreenController::setQuality(int value)
{
    value = value >= 1080 ? 1080 : 720;
    if (value != m_quality) {
        m_quality = value;
        emit qualityChanged();
    }
}

void ScreenController::setFramesPerSecond(int value)
{
    value = value >= 30 ? 30 : 15;
    if (value != m_framesPerSecond) {
        m_framesPerSecond = value;
        emit qualityChanged();
    }
}

void ScreenController::setPreviewSink(QVideoSink *sink)
{
    m_previewSink = sink;
    if (sink)
        connect(sink, &QVideoSink::videoFrameChanged, this, &ScreenController::sampleOwn, Qt::UniqueConnection);
}

qreal ScreenController::pictureAspect() const
{
    const QSize size = m_frameSize.isEmpty() ? QSize(16, 9) : m_frameSize;
    const QRectF crop = m_crop.current();
    return qreal(size.width()) * crop.width() / (qreal(size.height()) * crop.height());
}

QString ScreenController::pictureDevice() const
{
    return picture::device(m_sharing ? QString() : m_remoteTrack, pictureAspect());
}

void ScreenController::samplePicture(const QVideoFrame &frame, bool own)
{
    // Only the picture on screen: the presenter's own, or the one received.
    if (own != m_sharing || !frame.isValid() || frame.width() <= 0 || frame.height() <= 0)
        return;
    if (m_sinceSample.isValid() && m_sinceSample.elapsed() < 900)
        return;
    m_sinceSample.start();
    const QSize size = frame.size();
    const int width = 96;
    const int height = std::clamp(int(qRound(qreal(width) * size.height() / size.width())), 8, 220);
    const QImage sample = frame.toImage().scaled(width, height, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    if (sample.isNull())
        return;
    const auto reading = picture::read(sample);
    const QRectF before = m_crop.current();
    m_crop.push(picture::barsCrop(reading, sample.size()));
    bool moved = before != m_crop.current() || size != m_frameSize;
    m_frameSize = size;
    if (!reading.box.isEmpty()) {
        QVariantList colors;
        for (const QColor &color : reading.colors)
            colors.append(picture::ambient(color));
        moved = moved || colors != m_ambient;
        m_ambient = colors;
    }
    if (moved)
        emit pictureChanged();
}

void ScreenController::captureSample(const QString &kind)
{
    if (qEnvironmentVariableIsEmpty("KATSODI_CAPTURE"))
        return;
    // An upright phone screen inside a sideways frame (bars left and right),
    // or a whole computer screen; coloured so the ambient light shows.
    const bool phone = kind == QLatin1StringView("phone");
    QImage image(phone ? QSize(2400, 1080) : QSize(1920, 1080), QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter painter(&image);
    const QRect picture = phone ? QRect(936, 0, 528, 1080) : image.rect();
    QLinearGradient gradient(picture.topLeft(), picture.topRight());
    gradient.setColorAt(0, phone ? QColor(0xd0, 0x20, 0x20) : QColor(0x1f, 0x8a, 0x4c));
    gradient.setColorAt(1, phone ? QColor(0x20, 0x40, 0xe0) : QColor(0xe0, 0xa0, 0x20));
    painter.fillRect(picture, gradient);
    painter.end();
    m_remoteTrack = phone ? QStringLiteral("demo-phone") : QStringLiteral("demo");
    m_remote = true;
    m_remoteAspect = qreal(image.width()) / image.height();
    resetPicture();
    emit changed();
    m_sampleFrames.setInterval(300);
    disconnect(&m_sampleFrames, nullptr, this, nullptr);
    connect(&m_sampleFrames, &QTimer::timeout, this, [this, image] {
        m_remote = true;
        if (m_remoteSink)
            m_remoteSink->setVideoFrame(QVideoFrame(image));
        emit changed();
    });
    m_sampleFrames.start();
}

void ScreenController::resetPicture()
{
    m_crop.reset();
    m_sinceSample.invalidate();
    m_frameSize = {};
    emit pictureChanged();
}

bool ScreenController::presenter() const
{
    return m_room->joined() && m_room->demoMine() && running(m_room->demoStatus());
}

void ScreenController::setState(const QString &state, const QString &errorKey)
{
    m_state = state;
    m_errorKey = errorKey;
    emit changed();
}

void ScreenController::setWanted(bool wanted)
{
    if (wanted == m_wanted)
        return;
    m_wanted = wanted;
    roomChanged();
}

void ScreenController::setVideoSink(QVideoSink *sink)
{
    m_engine->setVideoSink(sink);
    m_remoteSink = sink;
    if (sink)
        connect(sink, &QVideoSink::videoFrameChanged, this, &ScreenController::sampleRemote, Qt::UniqueConnection);
}

void ScreenController::roomChanged()
{
    const bool open = m_room->joined() && !m_room->closed() && !m_room->roomId().isEmpty();
    const bool active = open && running(m_room->demoStatus());
    if (m_room->roomId() != m_roomId && !m_roomId.isEmpty()) {
        disconnectDemo(); // another room, or none
    }
    if (!active) {
        // A browser asked for a moment ago waits for its demo to start: a
        // room update from before the request must not cancel it.
        if (!m_pendingBrowser.isEmpty() && m_pendingSince.isValid() && m_pendingSince.elapsed() > 20000)
            m_pendingBrowser.clear();
        m_canControl = false;
        m_remoteBrowser = false;
        m_drawingOpen = false;
        setMarks({}); // the drawing ends with its demo
        if (!m_roomId.isEmpty())
            disconnectDemo();
        m_beat.stop();
        emit changed();
        return;
    }
    // The presenter confirms its demo, sharing or not yet.
    if (presenter() && !m_beat.isActive()) {
        m_beat.start();
        beat();
    } else if (!presenter()) {
        m_beat.stop();
        if (m_sharing)
            stopCapture();
    }
    m_engine->setPaused(m_room->demoStatus() == QLatin1StringView("paused"));
    if (presenter() && !m_pendingBrowser.isEmpty() && !m_sharing)
        beginBrowser();
    // The data grant is in the token: a viewer reconnects when a host opens
    // or closes the channel, to send (or stop sending) input.
    if (m_room->demoChannelOpen() != m_lastChannelOpen) {
        m_lastChannelOpen = m_room->demoChannelOpen();
        if (!presenter() && !m_room->canControl() && !m_roomId.isEmpty()) {
            disconnectDemo();
            connectDemo();
        }
    }
    if ((m_wanted || m_sharing || presenter()) && m_roomId.isEmpty())
        connectDemo();
    emit changed();
}

void ScreenController::connectDemo()
{
    if (m_room->roomId().isEmpty() || !m_engine->available())
        return;
    m_roomId = m_room->roomId();
    const quint64 generation = ++m_generation;
    setState(QStringLiteral("connecting"));
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/demo/token").arg(m_roomId), {}, this,
                [this, generation](const QJsonObject &body, const ApiError *error) {
        if (generation != m_generation)
            return;
        if (error) {
            setState(QStringLiteral("error"),
                     error->code == QLatin1StringView("not_configured") ? QStringLiteral("screenUnavailable")
                                                                        : error->messageKey);
            // No retry on every poll: a new demo or room tries again.
            return;
        }
        const QString url = body.value(QLatin1StringView("url")).toString();
        const QString token = body.value(QLatin1StringView("token")).toString();
        const QUrl parsed(url);
        if ((parsed.scheme() != QLatin1StringView("wss") && parsed.scheme() != QLatin1StringView("https"))
            || token.isEmpty() || token.size() > 8192) {
            setState(QStringLiteral("error"), QStringLiteral("errorServer"));
            return;
        }
        m_mayPublish = body.value(QLatin1StringView("publish")).toBool();
        m_engine->connectRoom(generation, url, token);
    });
}

void ScreenController::disconnectDemo()
{
    stopCapture();
    m_retry.stop();
    m_retries = 0;
    ++m_generation;
    m_connected = 0;
    m_roomId.clear();
    m_mayPublish = false;
    m_engine->disconnectRoom();
    m_remote = false;
    setState(QStringLiteral("off"));
}

void ScreenController::shutdown()
{
    m_beat.stop();
    stopCapture();
    m_engine->disconnectRoom();
}

void ScreenController::beat()
{
    const QString roomId = m_room->roomId();
    if (roomId.isEmpty())
        return;
    m_api->post(QStringLiteral("/api/native/v1/rooms/%1/demo/beat").arg(roomId), {}, this,
                [this, roomId](const QJsonObject &, const ApiError *error) {
        // A refusal means the demo was ended (by a host or by time): stop.
        if (error && !error->retryable && roomId == m_room->roomId()) {
            m_beat.stop();
            stopCapture();
        }
    });
}

namespace {
QString dataUrl(const QImage &image, const char *format, int quality = -1)
{
    if (image.isNull())
        return {};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format, quality);
    return QStringLiteral("data:image/%1;base64,").arg(QString::fromLatin1(format).toLower())
           + QString::fromLatin1(bytes.toBase64());
}
} // namespace

void ScreenController::refreshSources()
{
    // Screens at once (a grab of the user's own screens, shown only in the
    // picker); windows on a worker thread, since PrintWindow may be slow.
    m_sources.clear();
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        ShareSource source;
        source.kind = ShareSource::Kind::Screen;
        source.screen = i;
        const QSize size = screens[i]->size() * screens[i]->devicePixelRatio();
        source.title = QStringLiteral("%1 · %2×%3").arg(screens[i]->name().left(60)).arg(size.width()).arg(size.height());
        source.preview = screens[i]->grabWindow(0).toImage().scaled(480, 270, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_sources.append(source);
    }
    publishSources();
    m_loadingSources = true;
    emit sourcesChanged();
    const quint64 generation = ++m_sourcesGeneration;
    const quint32 self = quint32(QCoreApplication::applicationPid());
    QPointer<ScreenController> guard(this);
    std::thread([guard, generation, self] {
        QList<ShareSource> windows = listWindowSources(self);
        QMetaObject::invokeMethod(qApp, [guard, generation, windows = std::move(windows)]() mutable {
            if (!guard || generation != guard->m_sourcesGeneration)
                return;
            guard->m_sources.append(windows);
            guard->m_loadingSources = false;
            guard->publishSources();
            emit guard->sourcesChanged();
        });
    }).detach();
}

void ScreenController::publishSources()
{
    m_sourceList.clear();
    for (int i = 0; i < m_sources.size(); ++i) {
        const ShareSource &source = m_sources.at(i);
        m_sourceList.append(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("kind"), source.kind == ShareSource::Kind::Screen ? QStringLiteral("screen") : QStringLiteral("window")},
            {QStringLiteral("name"), source.title},
            {QStringLiteral("preview"), dataUrl(source.preview, "JPEG", 80)},
            {QStringLiteral("icon"), dataUrl(source.icon, "PNG")},
            {QStringLiteral("minimized"), source.minimized}});
    }
}

void ScreenController::share(int index)
{
    if (!presenter() || m_sharing || index < 0 || index >= m_sources.size())
        return;
    // A connection that may not publish (made before this viewer became the
    // presenter, or failed) is replaced by a new one with a fresh grant.
    if (!m_roomId.isEmpty() && (!m_connected || !m_mayPublish))
        disconnectDemo();
    const ShareSource source = m_sources.at(index);
    m_capture.setScreenCapture(nullptr);
    m_capture.setWindowCapture(nullptr);
    m_foreign.reset();
    if (source.kind == ShareSource::Kind::Screen) {
        const QList<QScreen *> screens = QGuiApplication::screens();
        if (source.screen < 0 || source.screen >= screens.size())
            return;
        m_screenCapture.setScreen(screens.at(source.screen));
        m_capture.setScreenCapture(&m_screenCapture);
        m_screenCapture.start();
    } else {
        // Qt captures a window given as a QWindow; a foreign one wraps the handle.
        m_foreign.reset(QWindow::fromWinId(WId(source.window)));
        const QCapturableWindow window(m_foreign.get());
        if (!m_foreign || !window.isValid()) {
            m_foreign.reset();
            setState(m_state, QStringLiteral("screenCaptureFailed"));
            return;
        }
        m_windowCapture.setWindow(window);
        m_capture.setWindowCapture(&m_windowCapture);
        m_windowCapture.start();
    }
    m_shareProcess = source.kind == ShareSource::Kind::Window ? windowProcess(source.window) : 0;
    m_sharing = true;
    resetPicture();
    m_publishStarted = false;
    m_sinceFrame.invalidate();
    setState(m_state); // clears an earlier error
    if (m_roomId.isEmpty())
        connectDemo();
}

void ScreenController::onFrame(const QVideoFrame &frame)
{
    if (!m_sharing || !frame.isValid())
        return;
    const qint64 interval = 1000 / m_framesPerSecond;
    if (m_sinceFrame.isValid() && m_sinceFrame.elapsed() < interval)
        return;
    m_sinceFrame.start();
    // The presenter sees what is shared, even before the connection is up.
    if (m_previewSink)
        m_previewSink->setVideoFrame(frame);
    if (!m_connected || !m_mayPublish || m_room->demoStatus() == QLatin1StringView("paused"))
        return;
    pushImage(frame.toImage());
}

void ScreenController::pushImage(const QImage &image)
{
    if (image.isNull() || !m_connected || !m_mayPublish || m_room->demoStatus() == QLatin1StringView("paused"))
        return;
    if (!m_publishStarted) {
        m_publishStarted = true;
        const int fps = effectiveFramesPerSecond();
        const int height = effectiveQuality();
        m_engine->startPublishing(publishedSize(image.size(), height), fps, bitrateFor(height, fps),
                                  m_browserSession || fps >= 30);
        startSound();
    }
    m_engine->pushFrame(image);
}

void ScreenController::stopCapture()
{
    const bool was = m_sharing;
    m_sharing = false;
    if (was)
        resetPicture();
    m_screenCapture.stop();
    m_windowCapture.stop();
    m_capture.setScreenCapture(nullptr);
    m_capture.setWindowCapture(nullptr);
    m_foreign.reset();
    stopSound();
    if (m_browserSession && m_browser)
        m_browser->stop();
    if (m_browserSession) {
        m_browserSession = false;
        m_controllers.clear();
        m_controlAll = false;
        m_announce.stop();
        emit controlChanged();
    }
    if (m_previewSink)
        m_previewSink->setVideoFrame({});
    if (m_publishStarted)
        m_engine->stopPublishing();
    m_publishStarted = false;
    if (was)
        emit changed();
}

void ScreenController::stopSharing()
{
    stopCapture();
    stop();
}

void ScreenController::post(const QString &suffix, const QJsonObject &body, bool remove)
{
    const QString roomId = m_room->roomId();
    if (roomId.isEmpty() || m_busy)
        return;
    m_busy = true;
    m_errorKey.clear();
    emit changed();
    auto done = [this](const QJsonObject &, const ApiError *error) {
        m_busy = false;
        if (error) {
            m_errorKey = error->code == QLatin1StringView("demo_busy") ? QStringLiteral("demoBusy") : error->messageKey;
            m_pendingBrowser.clear(); // no demo: no browser to start
        }
        emit changed();
        m_room->retry(); // show the new demo state at once
    };
    const QString path = QStringLiteral("/api/native/v1/rooms/%1/demo%2").arg(roomId, suffix);
    if (remove)
        m_api->del(path, this, done);
    else
        m_api->post(path, body, this, done);
}

bool ScreenController::request(const QString &url)
{
    if (!m_room->joined() || !isAcceptableSource(url))
        return false;
    post({}, QJsonObject{{QStringLiteral("url"), url.trimmed()}});
    return true;
}

bool ScreenController::requestWindow()
{
    if (!m_room->joined())
        return false;
    post({}, QJsonObject{{QStringLiteral("url"), QJsonValue::Null}});
    return true;
}

bool ScreenController::shareForeground()
{
    if (!presenter() || m_sharing)
        return false;
    auto source = foregroundWindowSource(quint32(QCoreApplication::applicationPid()));
    if (!source)
        return false;
    m_sources.append(*source);
    share(int(m_sources.size()) - 1);
    return true;
}

void ScreenController::decide(bool accept)
{
    if (m_room->canControl())
        post(QStringLiteral("/decision"), QJsonObject{{QStringLiteral("accept"), accept}});
}

void ScreenController::togglePause()
{
    if (m_room->canControl() && running(m_room->demoStatus()))
        post(QStringLiteral("/pause"),
             QJsonObject{{QStringLiteral("paused"), m_room->demoStatus() == QLatin1StringView("live")}});
}

void ScreenController::stop()
{
    if (!m_room->demoStatus().isEmpty())
        post({}, {}, true);
}

bool ScreenController::startBrowser(const QString &typed)
{
    const QString url = BrowserController::resolve(typed);
    if (!m_browser || !m_browser->available() || !m_room->canControl() || !m_room->demoStatus().isEmpty()
        || !isAcceptableSource(url))
        return false;
    m_pendingBrowser = url.trimmed();
    m_pendingSince.start();
    emit changed(); // the stage shows the browser tab while it starts
    request(m_pendingBrowser);
    return true;
}

void ScreenController::beginBrowser()
{
    const QString url = std::exchange(m_pendingBrowser, {});
    QWindow *window = QGuiApplication::focusWindow();
    if (!window && !QGuiApplication::topLevelWindows().isEmpty())
        window = QGuiApplication::topLevelWindows().first();
    if (!presenter() || !m_browser || !window)
        return;
    if (!m_roomId.isEmpty() && (!m_connected || !m_mayPublish))
        disconnectDemo();
    m_browserSession = true; // the effective rate and size below are the browser's
    const QSize box = effectiveQuality() >= 1080 ? QSize(1920, 1080) : QSize(1280, 720);
    if (!m_browser->start(window, url, box, effectiveFramesPerSecond())) {
        m_browserSession = false;
        setState(m_state, QStringLiteral("browserFailed"));
        return;
    }
    m_browserSession = true;
    m_sharing = true;
    resetPicture();
    m_publishStarted = false;
    m_controllers.clear();
    m_controlAll = false;
    m_announce.start();
    emit controlChanged();
    setState(m_state);
    if (m_roomId.isEmpty())
        connectDemo();
}

void ScreenController::setControl(const QString &identity, bool allowed)
{
    if (!m_browserSession || !isUuid(identity) || identity.toLower() == m_room->viewerId())
        return;
    const QString id = identity.toLower();
    if (allowed && !m_controllers.contains(id))
        m_controllers.append(id);
    else if (!allowed)
        m_controllers.removeAll(id);
    emit controlChanged();
    announceControl();
    syncChannel();
}

void ScreenController::setControlAll(bool allowed)
{
    if (!m_browserSession)
        return;
    m_controlAll = allowed;
    if (!allowed)
        m_controllers.clear();
    emit controlChanged();
    announceControl();
    syncChannel();
}

void ScreenController::syncChannel()
{
    // Members who are not hosts may send data only while a host opened the
    // demo channel; open it while any of them has control, close it after.
    bool needed = m_controlAll || m_drawingOpen;
    for (const QVariant &member : m_room->members()) {
        const QVariantMap entry = member.toMap();
        const QString role = entry.value(QStringLiteral("role")).toString();
        if (m_controllers.contains(entry.value(QStringLiteral("id")).toString().toLower())
            && role != QLatin1StringView("owner") && role != QLatin1StringView("moderator"))
            needed = true;
    }
    if (m_room->canControl() && needed != m_room->demoChannelOpen())
        post(QStringLiteral("/annotations"), QJsonObject{{QStringLiteral("open"), needed}});
}

void ScreenController::announceControl()
{
    if (!m_browserSession || !m_connected)
        return;
    QJsonArray ids;
    for (const QString &id : m_controllers)
        ids.append(id);
    const QJsonObject message{{"t", "control"}, {"all", m_controlAll}, {"ids", ids}};
    m_engine->publishData(QJsonDocument(message).toJson(QJsonDocument::Compact), true, {});
}

void ScreenController::sendInput(const QVariantMap &event)
{
    // The host of a shared browser drives it directly.
    if (m_browserSession && m_browser) {
        QJsonObject message = QJsonObject::fromVariantMap(event);
        message.insert(QStringLiteral("t"), QStringLiteral("input"));
        m_browser->input(message);
        return;
    }
    if (!m_canControl || m_sharing || m_room->demoUserId().isEmpty())
        return;
    QJsonObject message = QJsonObject::fromVariantMap(event);
    message.insert(QStringLiteral("t"), QStringLiteral("input"));
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    // Pointer moves may be lost; clicks, wheel and keys must arrive.
    const bool reliable = !(event.value(QStringLiteral("type")) == QLatin1StringView("mouse")
                            && event.value(QStringLiteral("action")) == QLatin1StringView("move"));
    m_engine->publishData(payload, reliable, m_room->demoUserId());
}

void ScreenController::onData(const QString &identity, const QByteArray &payload, const QString &topic)
{
    if (topic == QLatin1StringView("demo")) {
        onDrawing(identity.toLower(), payload);
        return;
    }
    const QJsonObject message = QJsonDocument::fromJson(payload).object();
    const QString kind = message.value(QLatin1StringView("t")).toString();
    const QString sender = identity.toLower();
    if (kind == QLatin1StringView("control")) {
        // Only the presenter says who may control.
        if (m_sharing || sender != m_room->demoUserId())
            return;
        const QString me = m_room->viewerId();
        bool allowed = message.value(QLatin1StringView("all")).toBool();
        for (const QJsonValue &id : message.value(QLatin1StringView("ids")).toArray())
            allowed = allowed || id.toString() == me;
        if (allowed != m_canControl || !m_remoteBrowser) {
            m_canControl = allowed;
            m_remoteBrowser = true;
            emit controlChanged();
            emit changed();
        }
        return;
    }
    if (kind != QLatin1StringView("input") || !m_browserSession || !m_browser)
        return;
    if (!m_controlAll && !m_controllers.contains(sender))
        return;
    // At most 80 messages a second from one member.
    const qint64 second = m_clock.elapsed() / 1000;
    auto &rate = m_rate[sender];
    if (rate.first != second)
        rate = {second, 0};
    if (++rate.second > 80)
        return;
    m_browser->input(message);
}

bool ScreenController::trustedAuthor(const QString &identity) const
{
    const QString id = identity.toLower();
    if (id == m_room->demoUserId())
        return true;
    for (const QVariant &member : m_room->members()) {
        const QVariantMap entry = member.toMap();
        if (entry.value(QStringLiteral("id")).toString().toLower() == id) {
            const QString role = entry.value(QStringLiteral("role")).toString();
            return role == QLatin1StringView("owner") || role == QLatin1StringView("moderator");
        }
    }
    return false;
}

bool ScreenController::canModerateDrawing() const
{
    return running(m_room->demoStatus()) && (presenter() || m_room->canControl());
}

bool ScreenController::canDraw() const
{
    return running(m_room->demoStatus()) && (canModerateDrawing() || m_room->demoChannelOpen());
}

bool ScreenController::drawingOpen() const { return m_room->demoChannelOpen(); }

QString ScreenController::drawColor(const QString &author) const { return annotations::authorColor(author.toLower()); }

void ScreenController::setMarks(const QJsonArray &marks)
{
    if (marks == m_marks)
        return;
    m_marks = marks;
    emit marksChanged();
}

void ScreenController::setDrawingOpen(bool open)
{
    if (!m_room->canControl())
        return;
    m_drawingOpen = open;
    syncChannel();
}

void ScreenController::onDrawing(const QString &author, const QByteArray &payload)
{
    // At most 60 drawing messages a second from one member.
    const qint64 second = m_clock.elapsed() / 1000;
    auto &rate = m_rate[QStringLiteral("draw:") + author];
    if (rate.first != second)
        rate = {second, 0};
    if (++rate.second > 60)
        return;
    const QJsonObject signal = annotations::validSignal(QJsonDocument::fromJson(payload).object());
    if (signal.isEmpty())
        return;
    if (signal.value(QLatin1StringView("t")).toString() == QLatin1StringView("pointer")) {
        emit pointerMoved(author, signal.value(QLatin1StringView("x")).toDouble(), signal.value(QLatin1StringView("y")).toDouble());
        return;
    }
    setMarks(annotations::apply(m_marks, signal, author, trustedAuthor(author)));
}

void ScreenController::draw(const QVariantMap &message)
{
    if (!canDraw() || !m_connected)
        return;
    const QJsonObject signal = annotations::validSignal(QJsonObject::fromVariantMap(message));
    if (signal.isEmpty())
        return;
    const QString me = m_room->viewerId();
    const QString kind = signal.value(QLatin1StringView("t")).toString();
    if (kind == QLatin1StringView("clear") && signal.value(QLatin1StringView("scope")).toString() == QLatin1StringView("all")
        && !canModerateDrawing())
        return;
    if (kind == QLatin1StringView("pointer"))
        emit pointerMoved(me, signal.value(QLatin1StringView("x")).toDouble(), signal.value(QLatin1StringView("y")).toDouble());
    else
        setMarks(annotations::apply(m_marks, signal, me, canModerateDrawing()));
    // The pointer may be lost on the way; marks must arrive.
    m_engine->publishData(QJsonDocument(signal).toJson(QJsonDocument::Compact), kind != QLatin1StringView("pointer"), {},
                          QStringLiteral("demo"));
}

void ScreenController::setShareAudio(bool value)
{
    if (value == m_shareAudio)
        return;
    m_shareAudio = value;
    emit audioChanged();
    if (m_sharing && m_publishStarted)
        value ? startSound() : stopSound();
}

void ScreenController::setRemoteAudioMuted(bool value)
{
    if (value == m_remoteAudioMuted)
        return;
    m_remoteAudioMuted = value;
    m_engine->setRemoteAudioMuted(value);
    emit audioChanged();
}

void ScreenController::startSound()
{
    if (!m_shareAudio || m_audio.running())
        return;
    // The browser's or the window's application, with its child processes;
    // for a whole screen, everything but Katsodi (voice, room video, player).
    quint32 process = 0;
    bool include = true;
    if (m_browserSession && m_browser) {
        // The pages play in WebView2's browser process tree, which is not part
        // of the helper's tree for loopback capture (measured: the helper's
        // tree was silent, the browser's carried the page).
        process = m_browser->audioProcessId();
    } else if (m_shareProcess) {
        process = m_shareProcess;
    } else {
        process = quint32(QCoreApplication::applicationPid());
        include = false;
    }
    ScreenEngine *engine = m_engine;
    const bool started = process && m_audio.start(process, include, [engine](std::vector<std::int16_t> &&chunk) {
        engine->pushAudio(std::move(chunk));
    });
    if (started)
        m_engine->startAudio();
    m_audioState = started ? (include ? QStringLiteral("window") : QStringLiteral("system")) : QStringLiteral("unavailable");
    emit audioChanged();
}

void ScreenController::stopSound()
{
    if (m_audio.running()) {
        m_audio.stop();
        m_engine->stopAudio();
    }
    if (m_audioState != QLatin1StringView("off")) {
        m_audioState = QStringLiteral("off");
        emit audioChanged();
    }
}

} // namespace katsodi
