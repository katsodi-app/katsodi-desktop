#include <atomic>
// Live check of screen sharing against the LiveKit project in .env.local:
// run tools/screen-live-check.mjs, which mints a presenter token (may
// publish a screen share) and a viewer token (may only subscribe) for a
// throwaway room and starts this test.
//
// It captures only its own test window (Windows Graphics Capture through
// Qt Multimedia), never the screen or another application.

#include "media/livekit/LiveKitScreenEngine.h"
#include "domain/Annotations.h"
#include "platform/ProcessAudio.h"
#include "platform/ShareSources.h"
#include "presentation/BrowserController.h"
#include "presentation/ScreenController.h"

#include <QCapturableWindow>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMediaCaptureSession>
#include <QPainter>
#include <QRasterWindow>
#include <QSignalSpy>
#include <QTest>
#include <QVideoFrame>
#include <QVideoSink>
#include <QWindow>
#include <QJsonDocument>
#include <QJsonObject>
#include <QAudioFormat>
#include <QAudioSink>
#include <QBuffer>
#include <QMediaDevices>
#include <QWindowCapture>
#include <QtMath>

#include <cmath>

#include <algorithm>
#include <memory>

using namespace katsodi;

// A window that paints a moving pattern, so captured frames change.
class Pattern : public QRasterWindow {
public:
    int tick = 0;
    Pattern() { setFlag(Qt::WindowDoesNotAcceptFocus); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(QRect(QPoint(), size()), QColor(30, 160, 90)); // known green
        painter.fillRect(QRect((tick * 13) % qMax(1, width() - 80), 20, 80, 80), Qt::white);
    }
};

namespace katsodi { extern std::atomic<long long> g_screenFramesSent, g_screenFramesRead; }
using katsodi::g_screenFramesSent;
using katsodi::g_screenFramesRead;

class ScreenLive : public QObject {
    Q_OBJECT
    QString m_url, m_presenter, m_viewer, m_viewerOpen;

    static bool waitFor(const std::function<bool()> &condition, int ms)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < ms) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (condition())
                return true;
            QTest::qWait(10);
        }
        return false;
    }

private slots:
    void initTestCase()
    {
        m_url = qEnvironmentVariable("KATSODI_LK_URL");
        m_presenter = qEnvironmentVariable("KATSODI_LK_TOKEN_A");
        m_viewer = qEnvironmentVariable("KATSODI_LK_TOKEN_B");
        m_viewerOpen = qEnvironmentVariable("KATSODI_LK_TOKEN_C");
    }

    // The picker's list (Win32) finds a real window with a preview and icon,
    // and that window can be captured by its handle, as the client does.
    // Only this test's own window is captured.
    void pickerFindsAndCapturesAWindowByHandle()
    {
        Pattern window;
        window.setTitle(QStringLiteral("katsodi share check"));
        window.resize(640, 360);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(200);
        QElapsedTimer timer;
        timer.start();
        const QList<ShareSource> withSelf = listWindowSources(0);
        const qint64 listed = timer.elapsed();
        const auto found = std::find_if(withSelf.begin(), withSelf.end(), [&](const ShareSource &s) {
            return s.window == quintptr(window.winId());
        });
        QVERIFY2(found != withSelf.end(), "the test window was not listed");
        QCOMPARE(found->title, QStringLiteral("katsodi share check"));
        QVERIFY(!found->preview.isNull());
        // The pattern's green shows in the preview.
        const QColor colour = found->preview.pixelColor(found->preview.width() / 2, found->preview.height() * 3 / 4);
        QVERIFY2(qAbs(colour.green() - 160) < 30, qPrintable(colour.name()));
        qInfo("listed %lld windows with previews in %lld ms", qint64(withSelf.size()), listed);
        // The client excludes its own windows.
        for (const ShareSource &s : listWindowSources(quint32(QCoreApplication::applicationPid())))
            QVERIFY(s.window != quintptr(window.winId()));

        std::unique_ptr<QWindow> foreign(QWindow::fromWinId(window.winId()));
        const QCapturableWindow capturable(foreign.get());
        QVERIFY(capturable.isValid());
        QMediaCaptureSession capture;
        QWindowCapture windowCapture;
        QVideoSink sink;
        capture.setWindowCapture(&windowCapture);
        capture.setVideoSink(&sink);
        windowCapture.setWindow(capturable);
        int frames = 0;
        connect(&sink, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &frame) { frames += frame.isValid(); });
        windowCapture.start();
        // Windows Graphics Capture may wait for a change: keep the window painting.
        QTimer animate;
        connect(&animate, &QTimer::timeout, &window, [&] { ++window.tick; window.update(); });
        animate.start(50);
        QVERIFY2(waitFor([&] { return frames > 0; }, 10000), "no frame from the window captured by handle");
        windowCapture.stop();
    }

    void publishedSizeFitsTheBox()
    {
        QCOMPARE(ScreenController::publishedSize({2560, 1440}, 1080), QSize(1920, 1080));
        QCOMPARE(ScreenController::publishedSize({2560, 1440}, 720), QSize(1280, 720));
        QCOMPARE(ScreenController::publishedSize({801, 603}, 1080), QSize(800, 600));
        QCOMPARE(ScreenController::publishedSize({1444, 822}, 1080), QSize(1444, 820));
    }

    // The shared browser end to end: the presenter's real browser (helper in
    // browser mode) streams through LiveKit; a viewer whose token carries the
    // data grant sends keys that reach that browser; a viewer without it
    // cannot get a message through at all (LiveKit refuses it).
    void sharedBrowserOverLiveKit()
    {
        if (m_url.isEmpty() || m_viewerOpen.isEmpty())
            QSKIP("run tools/screen-live-check.mjs");
        LiveKitScreenEngine presenter, viewer, closedViewer;
        QVideoSink sink;
        viewer.setVideoSink(&sink);
        QSignalSpy up(&presenter, &ScreenEngine::connected);
        QSignalSpy viewerUp(&viewer, &ScreenEngine::connected);
        QSignalSpy closedUp(&closedViewer, &ScreenEngine::connected);
        presenter.connectRoom(1, m_url, m_presenter);
        viewer.connectRoom(1, m_url, m_viewerOpen);
        closedViewer.connectRoom(1, m_url, m_viewer);
        QVERIFY(waitFor([&] { return up.count() && viewerUp.count() && closedUp.count(); }, 20000));

        Pattern window;
        window.resize(960, 540);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        BrowserController browser(QUrl(QStringLiteral("http://127.0.0.1:8787")),
                                  QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        bool started = false;
        int browserFrames = 0;
        connect(&browser, &BrowserController::frame, this, [&](const QImage &image) {
            ++browserFrames;
            if (!started) {
                started = true;
                presenter.startPublishing(ScreenController::publishedSize(image.size(), 720), 15, 1'500'000, false);
            }
            presenter.pushFrame(image);
        });
        QVERIFY(browser.start(&window, QStringLiteral("https://example.com/"), QSize(1280, 720), 15));
        browser.setSurface(&window, 0, 0, 960, 540, true);
        int received = 0;
        connect(&sink, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &) { ++received; });
        QElapsedTimer timer;
        timer.start();
        const bool seen = waitFor([&] { return received > 0; }, 20000);
        qInfo("browser frames %d, publishing started %d, browser url %s, error %s", browserFrames, int(started),
              qPrintable(browser.url()), qPrintable(browser.errorKey()));
        QVERIFY2(seen, "the viewer saw no shared browser frame");
        qInfo("viewer: first shared-browser frame after %lld ms", timer.elapsed());

        // Input arrives at the presenter only from a viewer with the data grant.
        QStringList senders;
        QList<QPair<QString, QByteArray>> drawings; // (sender, message) on the "demo" topic
        connect(&presenter, &ScreenEngine::dataReceived, this,
                [&](const QString &identity, const QByteArray &payload, const QString &topic) {
            if (topic == QLatin1StringView("demo")) {
                drawings.append({identity, payload});
                return;
            }
            senders.append(identity);
            browser.input(QJsonDocument::fromJson(payload).object());
        });
        const auto key = [](const char *action, const char *name, int vk) {
            return QJsonDocument(QJsonObject{{"t", "input"}, {"type", "key"}, {"action", action}, {"key", name},
                                             {"code", name}, {"vk", vk}, {"text", vk == 13 && QByteArray(action) == "down" ? "\r" : ""}})
                .toJson(QJsonDocument::Compact);
        };
        closedViewer.publishData(key("down", "Tab", 9), true, QStringLiteral("native-presenter"));
        QTest::qWait(2000);
        QVERIFY2(senders.isEmpty(), "a viewer without the data grant got a message through");
        timer.restart();
        for (const auto &message : {key("down", "Tab", 9), key("up", "Tab", 9), key("down", "Enter", 13), key("up", "Enter", 13)})
            viewer.publishData(message, true, QStringLiteral("native-presenter"));
        QVERIFY2(waitFor([&] { return browser.url().contains("iana.org"); }, 15000), "the viewer's keys did not reach the browser");
        qInfo("viewer keys reached the presenter's browser in %lld ms (now %s); senders %s", timer.elapsed(),
              qPrintable(QUrl(browser.url()).host()), qPrintable(senders.join(',')));
        QVERIFY(senders.size() == 4 && senders.first() == QStringLiteral("native-viewer-open"));

        // Drawing (the website's protocol, topic "demo"): a stroke of 400
        // points (the largest the protocol allows) reaches the presenter whole.
        QJsonArray points;
        for (int i = 0; i < 400; ++i)
            points.append(QJsonArray{0.1 + i * 0.002, 0.5});
        const QByteArray stroke = QJsonDocument(QJsonObject{{"t", "stroke"}, {"id", "s1"}, {"tool", "pen"}, {"points", points}})
                                      .toJson(QJsonDocument::Compact);
        timer.restart();
        viewer.publishData(stroke, true, {}, QStringLiteral("demo"));
        QVERIFY2(waitFor([&] { return !drawings.isEmpty(); }, 10000), "the stroke did not reach the presenter");
        qInfo("drawing: a %lld-byte stroke arrived in %lld ms from %s", qint64(stroke.size()), timer.elapsed(),
              qPrintable(drawings.first().first));
        QCOMPARE(drawings.first().second, stroke);
        QVERIFY(!annotations::validSignal(QJsonDocument::fromJson(drawings.first().second).object()).isEmpty());

        // A new page shape: the presenter republishes; the viewer follows.
        QSize seenSize;
        connect(&sink, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &f) { seenSize = f.size(); });
        presenter.stopPublishing();
        QTest::qWait(500);
        const QSize wide = ScreenController::publishedSize({1680, 720}, 720);
        presenter.startPublishing(wide, 15, 1'500'000, false);
        QImage wideFrame(1680, 720, QImage::Format_RGB32);
        timer.restart();
        const bool reshaped = waitFor([&] {
            wideFrame.fill(QColor::fromHsv(int(timer.elapsed() / 10) % 360, 200, 200));
            presenter.pushFrame(wideFrame);
            return seenSize == wide;
        }, 20000);
        qInfo("republished %dx%d; viewer sees %dx%d after %lld ms", wide.width(), wide.height(), seenSize.width(),
              seenSize.height(), timer.elapsed());
        QVERIFY2(reshaped, "the viewer did not get the new shape");

        browser.stop();
        presenter.disconnectRoom();
        viewer.disconnectRoom();
        closedViewer.disconnectRoom();
        QTest::qWait(800);
    }

    // Watching together: a constantly moving page in the shared browser at
    // 1080p / 30 fps, published as the app does (smooth, 8 Mbps); the frame
    // rate is measured at the browser and at a viewer, with the size received.
    void sharedBrowserMotion()
    {
        if (m_url.isEmpty())
            QSKIP("run tools/screen-live-check.mjs");
        // KATSODI_MOTION_VIEWER=0: no viewer in this process (its decoding
        // would share the host's CPU, which a real viewer on another device does not).
        const bool withViewer = qEnvironmentVariable("KATSODI_MOTION_VIEWER", "1") != "0";
        LiveKitScreenEngine presenter, viewer;
        QVideoSink sink;
        viewer.setVideoSink(&sink);
        QSignalSpy up(&presenter, &ScreenEngine::connected);
        QSignalSpy viewerUp(&viewer, &ScreenEngine::connected);
        presenter.connectRoom(1, m_url, m_presenter);
        if (withViewer)
            viewer.connectRoom(1, m_url, m_viewer);
        QVERIFY(waitFor([&] { return up.count() && (!withViewer || viewerUp.count()); }, 20000));

        Pattern window;
        window.resize(960, 540);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        BrowserController browser(QUrl(QStringLiteral("http://127.0.0.1:8787")),
                                  QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        bool started = false;
        int browserFrames = 0;
        QSize browserSize;
        std::function<void(const QImage &)> push;
        connect(&browser, &BrowserController::frame, this, [&](const QImage &image) {
            if (push)
                push(image);
        });
        QElapsedTimer sincePush;
        push = [&](const QImage &image) {
            // As the app does: no more than 30 frames a second to the encoder.
            if (image.isNull() || (sincePush.isValid() && sincePush.elapsed() < 30))
                return;
            sincePush.start();
            ++browserFrames;
            browserSize = image.size();
            if (qEnvironmentVariable("KATSODI_MOTION_PUBLISH", "1") == "0")
                return; // measure the browser alone
            if (!started) {
                started = true;
                const int height = qEnvironmentVariableIsSet("KATSODI_MOTION_HEIGHT") ? qEnvironmentVariableIntValue("KATSODI_MOTION_HEIGHT") : 1080;
                presenter.startPublishing(ScreenController::publishedSize(image.size(), height), 30,
                                          qEnvironmentVariableIsSet("KATSODI_MOTION_BITRATE") ? qEnvironmentVariableIntValue("KATSODI_MOTION_BITRATE") : ScreenController::bitrateFor(height, 30), qEnvironmentVariable("KATSODI_MOTION_SMOOTH", "1") == "1");
            }
            presenter.pushFrame(image);
        };
        const int viewport = qEnvironmentVariableIsSet("KATSODI_MOTION_VIEWPORT") ? qEnvironmentVariableIntValue("KATSODI_MOTION_VIEWPORT") : 1080;
        QVERIFY(browser.start(&window, QStringLiteral("https://www.testufo.com/"), viewport >= 1080 ? QSize(1920, 1080) : QSize(1280, 720), 30));
        // The stage is small, as on a host's screen: the page must not shrink with it.
        browser.setSurface(&window, 0, 0, 480, 270, true);
        int received = 0;
        QSize receivedSize;
        connect(&sink, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &frame) {
            ++received;
            receivedSize = frame.size();
        });
        if (qEnvironmentVariable("KATSODI_MOTION_PUBLISH", "1") == "0" || !withViewer)
            QVERIFY(waitFor([&] { return browserFrames > 0; }, 25000));
        else
            QVERIFY2(waitFor([&] { return received > 0; }, 25000), "the viewer saw no frame");
        QTest::qWait(6000); // let the page load and the encoder settle
        const int browserStart = browserFrames, receivedStart = received;
        const long long sentStart = g_screenFramesSent, readStart = g_screenFramesRead;
        QElapsedTimer timer;
        timer.start();
        QTest::qWait(qEnvironmentVariableIsSet("KATSODI_MOTION_SECONDS") ? 1000 * qEnvironmentVariableIntValue("KATSODI_MOTION_SECONDS") : 10000);
        const double seconds = timer.elapsed() / 1000.0;
        const double browserFps = (browserFrames - browserStart) / seconds;
        const double viewerFps = (received - receivedStart) / seconds;
        qInfo("shared browser motion: browser %.1f fps at %dx%d; viewer %.1f fps at %dx%d", browserFps,
              browserSize.width(), browserSize.height(), viewerFps, receivedSize.width(), receivedSize.height());
        qInfo("  to the encoder %.1f fps, decoded at the viewer %.1f fps", (g_screenFramesSent - sentStart) / seconds,
              (g_screenFramesRead - readStart) / seconds);
        browser.stop();
        presenter.disconnectRoom();
        viewer.disconnectRoom();
        QTest::qWait(800);
        QVERIFY2(browserSize.width() >= 1600, "the page rendered below 1080p");
        if (withViewer)
            QVERIFY2(viewerFps >= 15, "the viewer got fewer than 15 frames a second");
    }

    // The demo's sound: this process plays a quiet tone, process loopback
    // capture picks it up, the presenter publishes it as screen-share audio
    // and a viewer receives it (its own playback muted).
    void shareAudioOverLiveKit()
    {
        if (m_url.isEmpty())
            QSKIP("run tools/screen-live-check.mjs");
        // A 440 Hz tone, played very quietly by this process.
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Int16);
        QByteArray pcm(48000 * 2 * 2 * 6, Qt::Uninitialized); // 6 s
        auto *samples = reinterpret_cast<qint16 *>(pcm.data());
        for (int i = 0; i < 48000 * 6; ++i)
            samples[2 * i] = samples[2 * i + 1] = qint16(8000 * std::sin(2 * M_PI * 440 * i / 48000.0));
        QBuffer tone(&pcm);
        tone.open(QIODevice::ReadOnly);
        QAudioSink speaker(QMediaDevices::defaultAudioOutput(), format);
        speaker.setVolume(0.05);
        speaker.start(&tone);

        std::atomic<int> chunks{0};
        std::atomic<double> peak{0};
        LiveKitScreenEngine presenter, viewer;
        viewer.setRemoteAudioMuted(true);
        QSignalSpy up(&presenter, &ScreenEngine::connected);
        QSignalSpy viewerUp(&viewer, &ScreenEngine::connected);
        QSignalSpy heard(&viewer, &ScreenEngine::remoteAudioChanged);
        presenter.connectRoom(1, m_url, m_presenter);
        viewer.connectRoom(1, m_url, m_viewer);
        QVERIFY(waitFor([&] { return up.count() && viewerUp.count(); }, 20000));
        presenter.startAudio();

        ProcessAudio capture;
        QElapsedTimer timer;
        timer.start();
        const bool started = capture.start(quint32(QCoreApplication::applicationPid()), true,
                                           [&](std::vector<std::int16_t> &&chunk) {
            double local = 0;
            for (std::int16_t v : chunk)
                local = std::max(local, std::abs(double(v)));
            if (local > peak)
                peak = local;
            ++chunks;
            presenter.pushAudio(std::move(chunk));
        });
        QVERIFY2(started, "process loopback capture did not start");
        QVERIFY2(waitFor([&] { return chunks > 50 && peak > 50; }, 8000), qPrintable(QString("peak %1").arg(peak.load())));
        qInfo("captured %d chunks of 20 ms, peak %.0f, in %lld ms", chunks.load(), peak.load(), timer.elapsed());
        QVERIFY2(waitFor([&] { return !heard.isEmpty() && heard.first().at(0).toBool(); }, 15000),
                 "the viewer received no demo sound");
        qInfo("viewer received the demo sound %lld ms after capture started", timer.elapsed());
        capture.stop();
        speaker.stop();
        presenter.stopAudio();
        presenter.disconnectRoom();
        viewer.disconnectRoom();
        QTest::qWait(800);
    }

    // The shared browser's sound, captured the way ScreenController does it:
    // a page in the helper plays music, and process loopback capture of the
    // browser's process tree must hear it. Needs no LiveKit.
    void sharedBrowserSound()
    {
        Pattern window;
        window.resize(640, 360);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        BrowserController browser(QUrl(QStringLiteral("http://127.0.0.1:8787")),
                                  QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        int frames = 0;
        connect(&browser, &BrowserController::frame, this, [&](const QImage &) { ++frames; });
        QVERIFY(browser.start(&window, QStringLiteral("https://www.soundhelix.com/examples/mp3/SoundHelix-Song-1.mp3"),
                              QSize(1280, 720), 30));
        browser.setSurface(&window, 0, 0, 640, 360, true);
        QVERIFY2(waitFor([&] { return frames > 0; }, 25000), "the shared browser showed no page");
        QTest::qWait(3000); // the file starts playing

        const auto listen = [&](quint32 process, const char *what) {
            std::atomic<int> chunks{0};
            std::atomic<double> peak{0};
            ProcessAudio capture;
            const bool started = capture.start(process, true, [&](std::vector<std::int16_t> &&chunk) {
                double local = 0;
                for (std::int16_t v : chunk)
                    local = std::max(local, std::abs(double(v)));
                if (local > peak)
                    peak = local;
                ++chunks;
            });
            waitFor([&] { return chunks > 150 && peak > 200; }, 6000);
            capture.stop();
            qInfo("shared browser sound via %s (pid %u): started %d, %d chunks, peak %.0f", what, process, int(started),
                  chunks.load(), peak.load());
            return started && peak > 200;
        };
        const bool helperTree = listen(browser.processId(), "the helper's process tree");
        const bool browserTree = browser.browserProcessId() && listen(browser.browserProcessId(), "the WebView2 browser's tree");
        // What ScreenController captures must be the tree that carries the sound.
        const bool chosen = listen(browser.audioProcessId(), "the process the app captures");
        browser.stop();
        QTest::qWait(800);
        qInfo("helper tree %d, browser tree %d", int(helperTree), int(browserTree));
        QVERIFY2(chosen, "no sound captured from the process the app captures");
    }

    void presenterToViewer()
    {
        if (m_url.isEmpty() || m_presenter.isEmpty() || m_viewer.isEmpty())
            QSKIP("run tools/screen-live-check.mjs");
        LiveKitScreenEngine presenter, viewer;
        QVideoSink sink;
        viewer.setVideoSink(&sink);
        QSignalSpy presenterUp(&presenter, &ScreenEngine::connected);
        QSignalSpy viewerUp(&viewer, &ScreenEngine::connected);
        QSignalSpy remote(&viewer, &ScreenEngine::remoteScreenChanged);
        QSignalSpy publishing(&presenter, &ScreenEngine::publishingChanged);
        QElapsedTimer timer;
        timer.start();
        presenter.connectRoom(1, m_url, m_presenter);
        viewer.connectRoom(1, m_url, m_viewer);
        QVERIFY(waitFor([&] { return presenterUp.count() && viewerUp.count(); }, 20000));
        qInfo("both connected after %lld ms", timer.elapsed());

        // Capture this test's own window, as the client captures a window.
        Pattern window;
        window.resize(960, 540);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QMediaCaptureSession capture;
        QWindowCapture windowCapture;
        QVideoSink captured;
        capture.setWindowCapture(&windowCapture);
        capture.setVideoSink(&captured);
        windowCapture.setWindow(QCapturableWindow(&window));
        int capturedFrames = 0;
        QSize capturedSize;
        bool started = false;
        QElapsedTimer sincePush;
        connect(&captured, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &frame) {
            ++capturedFrames;
            if (sincePush.isValid() && sincePush.elapsed() < 66)
                return;
            sincePush.start();
            const QImage image = frame.toImage();
            if (image.isNull())
                return;
            capturedSize = image.size();
            if (!started) {
                started = true;
                presenter.startPublishing(ScreenController::publishedSize(image.size(), 1080), 15, 5'000'000, false);
            }
            presenter.pushFrame(image);
        });
        windowCapture.start();
        QTimer animate;
        connect(&animate, &QTimer::timeout, &window, [&] { ++window.tick; window.requestUpdate(); window.update(); });
        animate.start(50);

        int received = 0;
        QSize receivedSize;
        QColor centre;
        connect(&sink, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &frame) {
            ++received;
            receivedSize = frame.size();
            if (received % 10 == 1) {
                const QImage image = frame.toImage();
                if (!image.isNull())
                    centre = image.pixelColor(image.width() / 2, image.height() * 3 / 4);
            }
        });
        timer.restart();
        QVERIFY2(waitFor([&] { return capturedFrames > 0; }, 10000), "no frame from window capture");
        qInfo("window capture: first frame after %lld ms, %dx%d", timer.elapsed(), capturedSize.width(),
              capturedSize.height());
        QVERIFY(waitFor([&] { return publishing.count() > 0; }, 10000));
        QVERIFY2(waitFor([&] { return received > 0; }, 15000), "viewer received no frame");
        qInfo("viewer: first frame %lld ms after capture started, %dx%d", timer.elapsed(), receivedSize.width(),
              receivedSize.height());
        QVERIFY(!remote.isEmpty() && remote.first().at(0).toBool());
        QCOMPARE(receivedSize, ScreenController::publishedSize(capturedSize, 1080));
        QVERIFY(waitFor([&] { return received >= 30; }, 15000));
        // The pattern's green survives encoding (tolerance for compression).
        qInfo("centre colour %d,%d,%d after %d frames", centre.red(), centre.green(), centre.blue(), received);
        QVERIFY(qAbs(centre.red() - 30) < 40 && qAbs(centre.green() - 160) < 40 && qAbs(centre.blue() - 90) < 40);

        // A host's pause: the track stays, frames stop.
        presenter.setPaused(true);
        QTest::qWait(1500);
        const int beforePause = received;
        QTest::qWait(2500);
        qInfo("frames while paused: %d", received - beforePause);
        QVERIFY(received - beforePause <= 2);
        presenter.setPaused(false);
        const int afterResume = received;
        QVERIFY2(waitFor([&] { return received > afterResume + 5; }, 10000), "frames did not resume");

        // Stopping the share ends the viewer's screen.
        windowCapture.stop();
        presenter.stopPublishing();
        QVERIFY(waitFor([&] { return remote.count() >= 2 && !remote.last().at(0).toBool(); }, 15000));
        qInfo("viewer saw the screen end; %d frames received in total", received);
        presenter.disconnectRoom();
        viewer.disconnectRoom();
        QTest::qWait(500);
    }
};

QTEST_MAIN(ScreenLive)
#include "tst_screen_live.moc"
