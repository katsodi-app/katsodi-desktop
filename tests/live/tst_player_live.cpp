// Live check of the provider-player helper against the real providers.
// Needs the standalone API (npm run native:api) for the player page and
// network access to YouTube, Vimeo and SoundCloud. Plays muted.
//
//   tst_player_live [-o report.txt]   (env KATSODI_API_ORIGIN, KATSODI_PLAYER_SHOTS=<folder>)

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QImage>
#include <QUrl>
#include <QQuickWindow>

#include <windows.h>
#include <QScreen>
#include <QTest>

// The client renders with Qt Quick (Direct3D 11 swap chain); the helper's
// child window has to appear over it, so the host is a QQuickWindow too.
class Host : public QQuickWindow {
public:
    Host()
    {
        setColor(QColor(20, 20, 30));
        setFlag(Qt::WindowDoesNotAcceptFocus); // never take focus from what the user is doing
    }
};

class PlayerLive : public QObject {
    Q_OBJECT
    Host m_window;
    QProcess m_helper;
    QByteArray m_buffer;
    QJsonObject m_last;
    QStringList m_events;
    qint64 m_generation = 0;

    void send(const QJsonObject &command)
    {
        m_helper.write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
    }
    void pump()
    {
        m_buffer += m_helper.readAllStandardOutput();
        qsizetype end;
        while ((end = m_buffer.indexOf('\n')) >= 0) {
            const QJsonObject event = QJsonDocument::fromJson(m_buffer.left(end)).object();
            m_buffer.remove(0, end + 1);
            // What the helper survived (a refused navigation, a helper process
            // that restarted) and what it did not.
            const QString ev = event.value(QLatin1StringView("ev")).toString();
            if (ev == QLatin1StringView("diag") || ev == QLatin1StringView("error"))
                qInfo("helper %s", QJsonDocument(event).toJson(QJsonDocument::Compact).constData());
            if (event.value(QLatin1StringView("ev")).toString() == QLatin1StringView("state")
                && qint64(event.value(QLatin1StringView("generation")).toDouble()) == m_generation) {
                m_last = event;
                for (const QJsonValue &e : event.value(QLatin1StringView("events")).toArray())
                    m_events.append(e.toString());
            }
        }
    }
    bool waitFor(const std::function<bool()> &condition, int ms)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < ms) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            m_helper.waitForReadyRead(50);
            pump();
            if (condition())
                return true;
        }
        return false;
    }
    QImage ownWindowImage()
    {
        const HWND window = HWND(m_window.winId());
        RECT rect;
        GetClientRect(window, &rect);
        const int w = rect.right, h = rect.bottom;
        HDC screen = GetDC(nullptr);
        HDC memory = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
        HGDIOBJ old = SelectObject(memory, bitmap);
        PrintWindow(window, memory, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
        QImage image(w, h, QImage::Format_ARGB32);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        GetDIBits(memory, bitmap, 0, UINT(h), image.bits(), &info, DIB_RGB_COLORS);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return image;
    }
    double position() const { return m_last.value(QLatin1StringView("position")).toDouble(); }
    bool playing() const { return m_last.value(QLatin1StringView("playing")).toBool(); }

    void exercise(const QString &kind, const QString &source)
    {
        ++m_generation;
        m_last = {};
        m_events.clear();
        QElapsedTimer timer;
        timer.start();
        send({{"op", "load"}, {"generation", double(m_generation)}, {"kind", kind}, {"source", source}, {"controls", true}});
        QVERIFY2(waitFor([&] { return m_last.value("ready").toBool() || !m_last.value("error").toString().isEmpty(); }, 40000),
                 "no ready state");
        QVERIFY2(m_last.value("error").toString().isEmpty(), qPrintable(m_last.value("error").toString() + " codecs " + QJsonDocument(m_last.value("codecs").toObject()).toJson(QJsonDocument::Compact)));
        qInfo("%s ready after %lld ms; codecs %s", qPrintable(kind), timer.elapsed(), QJsonDocument(m_last.value("codecs").toObject()).toJson(QJsonDocument::Compact).constData());
        send({{"op", "volume"}, {"value", 0}});
        timer.restart();
        send({{"op", "play"}});
        const bool started = waitFor([&] { return playing() && position() > 1.0; }, 30000);
        if (!started && !qEnvironmentVariableIsEmpty("KATSODI_PLAYER_SHOTS"))
            ownWindowImage().save(qEnvironmentVariable("KATSODI_PLAYER_SHOTS") + "/" + kind + "-not-playing.png");
        QVERIFY2(started,
                 qPrintable("did not play: " + QString::fromUtf8(QJsonDocument(m_last).toJson(QJsonDocument::Compact))));
        qInfo("%s playing after %lld ms, position %.1f s, duration %.1f s", qPrintable(kind), timer.elapsed(),
              position(), m_last.value("duration").toDouble());
        if (!qEnvironmentVariableIsEmpty("KATSODI_PLAYER_SHOTS")) {
            // Only this window's own content (with the helper's child window),
            // never the screen: other applications may be on top of it.
            ownWindowImage().save(qEnvironmentVariable("KATSODI_PLAYER_SHOTS") + "/" + kind + ".png");
        }
        send({{"op", "pause"}});
        QVERIFY2(waitFor([&] { return !playing(); }, 10000), "did not pause");
        timer.restart();
        send({{"op", "seek"}, {"position", 30.0}});
        QVERIFY2(waitFor([&] { return std::abs(position() - 30.0) < 2.0; }, 15000), "did not seek");
        qInfo("%s seeked to %.1f s in %lld ms; events %s", qPrintable(kind), position(), timer.elapsed(),
              qPrintable(m_events.join(',')));
        // A command for an older generation must not leak into the next load.
        send({{"op", "unload"}});
    }

private slots:
    void initTestCase()
    {
        m_window.resize(960, 540);
        m_window.setTitle("katsodi-player live check");
        m_window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&m_window));
        const QString origin = qEnvironmentVariable("KATSODI_API_ORIGIN", "http://127.0.0.1:8787");
        const QString helper = QCoreApplication::applicationDirPath() + "/katsodi-player.exe";
        m_helper.setProgram(helper);
        m_helper.setArguments({"--origin", origin, "--parent", QString::number(quintptr(m_window.winId()))});
        m_helper.start();
        QVERIFY2(m_helper.waitForStarted(5000), "helper did not start");
        send({{"op", "geometry"}, {"x", 0}, {"y", 0}, {"w", 960}, {"h", 540}});
        send({{"op", "visible"}, {"value", true}});
    }
    void youtube() { exercise("youtube", "https://www.youtube.com/watch?v=aqz-KE-bpKQ"); }
    void vimeo() { exercise("vimeo", "https://vimeo.com/22439234"); }
    // VK Video on the shared timeline (KATSODI_VK_EMBED: a video_ext.php
    // player link, as the server resolves it; VK refuses local http pages,
    // so this runs against https://katsodi.watch).
    void vk()
    {
        if (!qEnvironmentVariableIsSet("KATSODI_VK_EMBED"))
            QSKIP("set KATSODI_VK_EMBED and KATSODI_API_ORIGIN=https://katsodi.watch");
        exercise("vk", qEnvironmentVariable("KATSODI_VK_EMBED"));
    }
    // As the app loads it: the helper stays hidden (and 1 px) until the
    // source reports ready (PlayerController::pushGeometry), so VK has to
    // answer from a page that is not shown.
    void vkWhileHidden()
    {
        if (!qEnvironmentVariableIsSet("KATSODI_VK_EMBED"))
            QSKIP("set KATSODI_VK_EMBED and KATSODI_API_ORIGIN=https://katsodi.watch");
        send({{"op", "visible"}, {"value", false}});
        send({{"op", "geometry"}, {"x", 0}, {"y", 0}, {"w", 1}, {"h", 1}});
        ++m_generation;
        m_last = {};
        QElapsedTimer timer;
        timer.start();
        send({{"op", "load"}, {"generation", double(m_generation)}, {"kind", "vk"},
              {"source", qEnvironmentVariable("KATSODI_VK_EMBED")}, {"controls", true}});
        const bool answered = waitFor([&] { return m_last.value("ready").toBool() || !m_last.value("error").toString().isEmpty(); }, 40000);
        send({{"op", "geometry"}, {"x", 0}, {"y", 0}, {"w", 960}, {"h", 540}});
        send({{"op", "visible"}, {"value", true}});
        QVERIFY2(answered, "no ready state");
        QVERIFY2(m_last.value("error").toString().isEmpty(), qPrintable("error " + m_last.value("error").toString()));
        qInfo("vk ready while hidden after %lld ms", timer.elapsed());
        send({{"op", "unload"}});
    }
    // Players without an API (kind "frame"): the helper's frame script finds
    // the <video> in their frame and the page drives it on the timeline.
    // Public copies of Big Buck Bunny (Blender Foundation, CC BY).
    void framePlayers_data()
    {
        QTest::addColumn<QString>("source");
        QTest::newRow("ok") << "https://ok.ru/videoembed/8540390816";
        // Any other one by hand: KATSODI_FRAME_EMBED (a Kick, Drive or Rutube player link).
        if (qEnvironmentVariableIsSet("KATSODI_FRAME_EMBED"))
            QTest::newRow("manual") << qEnvironmentVariable("KATSODI_FRAME_EMBED");
    }
    void framePlayers()
    {
        QFETCH(QString, source);
        exercise("frame", source);
    }
    // Twitch's Embed API: KATSODI_TWITCH_EMBED, a player.twitch.tv link of a
    // past broadcast (?video=v…&parent=…) still online.
    void twitch()
    {
        if (!qEnvironmentVariableIsSet("KATSODI_TWITCH_EMBED"))
            QSKIP("set KATSODI_TWITCH_EMBED to a player.twitch.tv past-broadcast link");
        exercise("twitch", qEnvironmentVariable("KATSODI_TWITCH_EMBED"));
    }
    // Spotify and VK embeds (no shared timeline): their own player in the
    // frame; other hosts are refused by the page.
    void embedOnly_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("spotify album") << "https://open.spotify.com/embed/album/4aawyAB9vmqN3uQ7FjRGTy" << true;
        QTest::newRow("vk video") << "https://vk.com/video_ext.php?oid=-22822305&id=456242090&hash=4cdcc5a8fd7f0d3d" << true;
        QTest::newRow("other host") << "https://www.youtube.com/embed/aqz-KE-bpKQ" << false;
        // A real room's VK player (KATSODI_EMBED_URL), for manual checks.
        if (qEnvironmentVariableIsSet("KATSODI_EMBED_URL"))
            QTest::newRow("room embed") << qEnvironmentVariable("KATSODI_EMBED_URL") << true;
    }
    void embedOnly()
    {
        QFETCH(QString, source);
        QFETCH(bool, accepted);
        ++m_generation;
        m_last = {};
        send({{"op", "load"}, {"generation", double(m_generation)}, {"kind", "embed"}, {"source", source}, {"controls", false}});
        QVERIFY2(waitFor([&] { return m_last.value("ready").toBool() || !m_last.value("error").toString().isEmpty(); }, 20000),
                 "no answer");
        QCOMPARE(m_last.value("ready").toBool(), accepted);
        if (accepted) {
            // The provider's own player draws (KATSODI_EMBED_WAIT seconds for slow checks).
            QTest::qWait(1000 * (qEnvironmentVariableIntValue("KATSODI_EMBED_WAIT") > 0 ? qEnvironmentVariableIntValue("KATSODI_EMBED_WAIT") : 6));
            if (!qEnvironmentVariableIsEmpty("KATSODI_PLAYER_SHOTS"))
                ownWindowImage().save(qEnvironmentVariable("KATSODI_PLAYER_SHOTS") + "/embed-" + QString(QTest::currentDataTag()).replace(u' ', u'-') + ".png");
        } else {
            QCOMPARE(m_last.value("error").toString(), QStringLiteral("unsupported"));
        }
        send({{"op", "unload"}});
    }
    // Live channels (no seeking): KATSODI_LIVE_EMBEDS, "kind|player link"
    // pairs separated by spaces, e.g. a Twitch channel (twitch|https://player.twitch.tv/?channel=…&parent=katsodi.watch)
    // or a Kick channel (frame|https://player.kick.com/…). Ready and playing is the check.
    void liveChannels_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("source");
        for (const QString &pair : qEnvironmentVariable("KATSODI_LIVE_EMBEDS").split(u' ', Qt::SkipEmptyParts)) {
            const QStringList parts = pair.split(u'|');
            if (parts.size() == 2)
                QTest::newRow(qPrintable(QUrl(parts.at(1)).host())) << parts.at(0) << parts.at(1);
        }
    }
    void liveChannels()
    {
        QFETCH(QString, kind);
        QFETCH(QString, source);
        if (source.isEmpty())
            QSKIP("set KATSODI_LIVE_EMBEDS");
        ++m_generation;
        m_last = {};
        QElapsedTimer timer;
        timer.start();
        send({{"op", "load"}, {"generation", double(m_generation)}, {"kind", kind}, {"source", source}, {"controls", true}});
        QVERIFY2(waitFor([&] { return m_last.value("ready").toBool() || !m_last.value("error").toString().isEmpty(); }, 40000),
                 "no ready state");
        QVERIFY2(m_last.value("error").toString().isEmpty(), qPrintable(m_last.value("error").toString()));
        send({{"op", "volume"}, {"value", 0}});
        send({{"op", "play"}});
        const bool started = waitFor([&] { return playing(); }, 30000);
        if (!qEnvironmentVariableIsEmpty("KATSODI_PLAYER_SHOTS"))
            ownWindowImage().save(qEnvironmentVariable("KATSODI_PLAYER_SHOTS") + "/live-" + QUrl(source).host() + ".png");
        QVERIFY2(started, qPrintable("did not play: " + QString::fromUtf8(QJsonDocument(m_last).toJson(QJsonDocument::Compact))));
        qInfo("%s live: playing after %lld ms", qPrintable(QUrl(source).host()), timer.elapsed());
        send({{"op", "unload"}});
    }
    void soundcloud() { exercise("soundcloud", "https://soundcloud.com/forss/flickermood"); }
    // The app's music player (--mode music): the helper sits outside the
    // window's visible area, as MusicPlayerController places it, muted.
    void musicMode_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("source");
        QTest::newRow("youtube") << "youtube" << "https://www.youtube.com/watch?v=aqz-KE-bpKQ";
        QTest::newRow("soundcloud") << "soundcloud" << "https://soundcloud.com/forss/flickermood";
        // A set's track known only by id (a set read without API keys).
        QTest::newRow("soundcloud id") << "soundcloud" << "https:" "//api.soundcloud.com/tracks/2441326638";
        QTest::newRow("spotify") << "spotify" << "https://open.spotify.com/track/0VjIjW4GlUZAMYd2vXMi3b";
    }
    void musicMode()
    {
        QFETCH(QString, kind);
        QFETCH(QString, source);
        QProcess music;
        music.setProgram(QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        music.setArguments({"--origin", qEnvironmentVariable("KATSODI_API_ORIGIN", "http://127.0.0.1:8787"), "--parent",
                            QString::number(quintptr(m_window.winId())), "--mode", "music"});
        music.start();
        QVERIFY(music.waitForStarted(5000));
        auto command = [&](const QJsonObject &c) { music.write(QJsonDocument(c).toJson(QJsonDocument::Compact) + '\n'); };
        command({{"op", "geometry"}, {"x", -400}, {"y", -400}, {"w", 320}, {"h", 180}});
        command({{"op", "visible"}, {"value", true}});
        command({{"op", "load"}, {"generation", 1.0}, {"kind", kind}, {"source", source}, {"controls", false}});
        QByteArray buffer;
        QJsonObject last;
        QStringList seen;
        auto waitUntil = [&](const std::function<bool()> &condition, int ms) {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                music.waitForReadyRead(50);
                buffer += music.readAllStandardOutput();
                qsizetype end;
                while ((end = buffer.indexOf('\n')) >= 0) {
                    const QJsonObject event = QJsonDocument::fromJson(buffer.left(end)).object();
                    buffer.remove(0, end + 1);
                    seen.append(event.value("ev").toString());
                    if (event.value("ev").toString() == "state")
                        last = event;
                }
                if (condition())
                    return true;
            }
            return false;
        };
        QElapsedTimer timer;
        timer.start();
        const bool ready = waitUntil([&] { return last.value("ready").toBool() || !last.value("error").toString().isEmpty(); }, 40000);
        qInfo("%s: events %s; last %s", qPrintable(kind), qPrintable(seen.mid(0, 12).join(',')),
              QJsonDocument(last).toJson(QJsonDocument::Compact).left(300).constData());
        QVERIFY2(ready, "music mode: no ready state");
        QVERIFY2(last.value("error").toString().isEmpty(), qPrintable(last.value("error").toString()));
        qInfo("%s ready after %lld ms", qPrintable(kind), timer.elapsed());
        command({{"op", "volume"}, {"value", 0}});
        command({{"op", "play"}});
        timer.restart();
        QVERIFY2(waitUntil([&] { return last.value("playing").toBool() && last.value("position").toDouble() > 1.0; }, 30000),
                 "music mode: did not play");
        qInfo("%s playing after %lld ms, duration %.1f s", qPrintable(kind), timer.elapsed(), last.value("duration").toDouble());
        music.closeWriteChannel();
        if (!music.waitForFinished(5000))
            music.kill();
    }
    // Track after track: the second SoundCloud track loads in the same widget
    // (no new frame), much faster, and the page describes the track.
    void soundcloudSwitch()
    {
        QProcess music;
        music.setProgram(QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        music.setArguments({"--origin", qEnvironmentVariable("KATSODI_API_ORIGIN", "http://127.0.0.1:8787"), "--parent",
                            QString::number(quintptr(m_window.winId())), "--mode", "music"});
        music.start();
        QVERIFY(music.waitForStarted(5000));
        auto command = [&](const QJsonObject &c) { music.write(QJsonDocument(c).toJson(QJsonDocument::Compact) + '\n'); };
        command({{"op", "geometry"}, {"x", -400}, {"y", -400}, {"w", 320}, {"h", 180}});
        command({{"op", "visible"}, {"value", true}});
        QByteArray buffer;
        QJsonObject last;
        auto waitUntil = [&](const std::function<bool()> &condition, int ms) {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                music.waitForReadyRead(50);
                buffer += music.readAllStandardOutput();
                qsizetype end;
                while ((end = buffer.indexOf('\n')) >= 0) {
                    const QJsonObject event = QJsonDocument::fromJson(buffer.left(end)).object();
                    buffer.remove(0, end + 1);
                    if (event.value("ev").toString() == "state")
                        last = event;
                }
                if (condition())
                    return true;
            }
            return false;
        };
        auto ready = [&](int generation) {
            return qint64(last.value("generation").toDouble()) == generation && last.value("ready").toBool();
        };
        QElapsedTimer timer;
        timer.start();
        command({{"op", "load"}, {"generation", 1.0}, {"kind", "soundcloud"}, {"source", "https://soundcloud.com/forss/flickermood"}});
        QVERIFY2(waitUntil([&] { return ready(1); }, 40000), "first track not ready");
        const qint64 first = timer.elapsed();
        QVERIFY2(waitUntil([&] { return !last.value("meta").toObject().value("title").toString().isEmpty(); }, 10000),
                 "no track details from the widget");
        qInfo("first: ready after %lld ms, details %s", first,
              QJsonDocument(last.value("meta").toObject()).toJson(QJsonDocument::Compact).left(200).constData());
        timer.restart();
        command({{"op", "load"}, {"generation", 2.0}, {"kind", "soundcloud"}, {"source", "https:" "//api.soundcloud.com/tracks/2441326638"}});
        QVERIFY2(waitUntil([&] { return ready(2); }, 20000), "second track not ready");
        const qint64 second = timer.elapsed();
        QVERIFY2(waitUntil([&] { return last.value("meta").toObject().value("title").toString().contains("GTAVI"); }, 10000),
                 qPrintable("second track's details missing: " + QJsonDocument(last).toJson(QJsonDocument::Compact).left(300)));
        qInfo("second: ready after %lld ms (same widget), details %s", second,
              QJsonDocument(last.value("meta").toObject()).toJson(QJsonDocument::Compact).left(200).constData());
        command({{"op", "volume"}, {"value", 0}});
        command({{"op", "play"}});
        QVERIFY2(waitUntil([&] { return last.value("playing").toBool() && last.value("position").toDouble() > 0.5; }, 20000),
                 "second track did not play");
        music.closeWriteChannel();
        if (!music.waitForFinished(5000))
            music.kill();
    }
    // Service mode (--mode service): a public page with a <video> stands in for
    // a subscription service. The page script finds the video and answers
    // poll/play/seek/pause like the player page, with the load's generation.
    void serviceMode()
    {
        QProcess service;
        service.setProgram(QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        service.setArguments({"--origin", qEnvironmentVariable("KATSODI_API_ORIGIN", "http://127.0.0.1:8787"), "--parent",
                              QString::number(quintptr(m_window.winId())), "--mode", "service"});
        service.start();
        QVERIFY(service.waitForStarted(5000));
        auto command = [&](const QJsonObject &c) { service.write(QJsonDocument(c).toJson(QJsonDocument::Compact) + '\n'); };
        command({{"op", "geometry"}, {"x", 0}, {"y", 0}, {"w", 480}, {"h", 270}, {"radius", 13}});
        command({{"op", "visible"}, {"value", true}});
        command({{"op", "load"}, {"generation", 7.0}, {"kind", "service"},
                 {"source", "https:" "//interactive-examples.mdn.mozilla.net/media/cc0-videos/flower.mp4"}});
        QByteArray buffer;
        QJsonObject last;
        QStringList seen;
        auto waitUntil = [&](const std::function<bool()> &condition, int ms) {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                service.waitForReadyRead(50);
                buffer += service.readAllStandardOutput();
                qsizetype end;
                while ((end = buffer.indexOf('\n')) >= 0) {
                    const QJsonObject event = QJsonDocument::fromJson(buffer.left(end)).object();
                    buffer.remove(0, end + 1);
                    seen.append(event.value("ev").toString());
                    if (event.value("ev").toString() == "state")
                        last = event;
                }
                if (condition())
                    return true;
            }
            return false;
        };
        QVERIFY2(waitUntil([&] { return seen.contains("page"); }, 30000), "service mode: page did not load");
        QVERIFY2(waitUntil([&] { return last.value("ready").toBool(); }, 20000), "service mode: no video found");
        QCOMPARE(qint64(last.value("generation").toDouble()), 7);
        QVERIFY(last.value("url").toString().startsWith("https:" "//interactive-examples.mdn.mozilla.net/"));
        command({{"op", "volume"}, {"value", 0}});
        command({{"op", "play"}});
        QVERIFY2(waitUntil([&] { return last.value("playing").toBool() && last.value("position").toDouble() > 0.5; }, 15000),
                 "service mode: did not play");
        command({{"op", "seek"}, {"position", 3.0}});
        command({{"op", "pause"}});
        QVERIFY2(waitUntil([&] { return !last.value("playing").toBool() && std::abs(last.value("position").toDouble() - 3.0) < 1.0; }, 10000),
                 qPrintable("service mode: seek/pause failed: " + QJsonDocument(last).toJson(QJsonDocument::Compact)));
        qInfo("service mode: events %s; last %s", qPrintable(seen.mid(0, 10).join(',')),
              QJsonDocument(last).toJson(QJsonDocument::Compact).left(300).constData());
        service.closeWriteChannel();
        if (!service.waitForFinished(5000))
            service.kill();
    }
    // The shared browser (--mode browser): a real site streams JPEG frames,
    // a member's keys reach the page, the host's own network is refused and
    // the page keeps painting while its window is off screen.
    void sharedBrowser()
    {
        QProcess browser;
        QByteArray buffer;
        QList<QJsonObject> navs;
        int frames = 0;
        QImage firstFrame;
        QJsonObject blocker;
        QByteArray lastJpeg;
        auto pumpBrowser = [&] {
            buffer += browser.readAllStandardOutput();
            qsizetype end;
            while ((end = buffer.indexOf('\n')) >= 0) {
                const QJsonObject event = QJsonDocument::fromJson(buffer.left(end)).object();
                buffer.remove(0, end + 1);
                const QString kind = event.value("ev").toString();
                if (kind == "nav")
                    navs.append(event);
                else if (kind == "blocker")
                    blocker = event;
                else if (kind == "frame") {
                    ++frames;
                    lastJpeg = event.value("jpeg").toString().toLatin1();
                    if (firstFrame.isNull())
                        firstFrame = QImage::fromData(QByteArray::fromBase64(event.value("jpeg").toString().toLatin1()), "JPEG");
                }
            }
        };
        auto wait = [&](const std::function<bool()> &condition, int ms) {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                browser.waitForReadyRead(30);
                pumpBrowser();
                if (condition())
                    return true;
            }
            return false;
        };
        auto command = [&](const QJsonObject &c) { browser.write(QJsonDocument(c).toJson(QJsonDocument::Compact) + '\n'); };
        const QString url = [&] { return navs.isEmpty() ? QString() : navs.last().value("url").toString(); }();
        Q_UNUSED(url);
        auto current = [&] { return navs.isEmpty() ? QString() : navs.last().value("url").toString(); };

        browser.setProgram(QCoreApplication::applicationDirPath() + "/katsodi-player.exe");
        browser.setArguments({"--mode", "browser", "--origin", qEnvironmentVariable("KATSODI_API_ORIGIN", "http://127.0.0.1:8787"),
                              "--parent", QString::number(quintptr(m_window.winId()))});
        if (const QString port = qEnvironmentVariable("KATSODI_PROBE_DEVTOOLS"); !port.isEmpty()) {
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", "--remote-debugging-port=" + port);
            browser.setProcessEnvironment(environment);
        }
        browser.start();
        QVERIFY(browser.waitForStarted(5000));
        command({{"op", "geometry"}, {"x", 0}, {"y", 0}, {"w", 960}, {"h", 540}});
        command({{"op", "visible"}, {"value", true}});
        command({{"op", "screencast"}, {"fps", 10}, {"maxWidth", 1280}, {"maxHeight", 720}});
        QElapsedTimer timer;
        timer.start();
        command({{"op", "navigate"}, {"url", "https://example.com/"}});
        QVERIFY2(wait([&] { return current().startsWith("https://example.com") && frames > 0; }, 20000), "no page or frames");
        qInfo("shared browser: page and first frame after %lld ms; frame %dx%d", timer.elapsed(), firstFrame.width(), firstFrame.height());
        // uBlock Origin Lite is loaded before the first page.
        qInfo("blocker: %s", QJsonDocument(blocker).toJson(QJsonDocument::Compact).constData());
        if (QFileInfo::exists(QCoreApplication::applicationDirPath() + "/extensions/ubolite/manifest.json"))
            QVERIFY2(blocker.value("ok").toBool(), "uBlock Origin Lite did not load");
        QVERIFY(!firstFrame.isNull());

        // Typing as people do: a search field with focus, text, Backspace
        // (it must erase, not go back), Enter. The address shows what arrived.
        command({{"op", "navigate"}, {"url", "https://duckduckgo.com/"}});
        QVERIFY2(wait([&] { return current().startsWith("https://duckduckgo.com"); }, 20000), "the search page did not open");
        QTest::qWait(2500); // the field takes focus once the page has loaded
        command({{"op", "input"}, {"type", "text"}, {"text", "katsodi"}});
        command({{"op", "input"}, {"type", "key"}, {"action", "down"}, {"key", "Backspace"}, {"code", "Backspace"}, {"vk", 8}});
        command({{"op", "input"}, {"type", "key"}, {"action", "up"}, {"key", "Backspace"}, {"code", "Backspace"}, {"vk", 8}});
        command({{"op", "input"}, {"type", "key"}, {"action", "down"}, {"key", "Enter"}, {"code", "Enter"}, {"vk", 13}, {"text", "\r"}});
        command({{"op", "input"}, {"type", "key"}, {"action", "up"}, {"key", "Enter"}, {"code", "Enter"}, {"vk", 13}});
        const bool typed = wait([&] { return current().contains("q=katsod&") || current().endsWith("q=katsod"); }, 15000);
        qInfo("typing: %s", qPrintable(current().left(120)));
        QVERIFY2(typed, "typed text, Backspace and Enter did not reach the search field");
        command({{"op", "navigate"}, {"url", "https://example.com/"}});
        QVERIFY(wait([&] { return current().startsWith("https://example.com"); }, 20000));
        QTest::qWait(1500);

        // Keys from a member: Tab to the page's only link, Enter follows it.
        const int before = navs.size();
        command({{"op", "input"}, {"type", "key"}, {"action", "down"}, {"key", "Tab"}, {"code", "Tab"}, {"vk", 9}});
        command({{"op", "input"}, {"type", "key"}, {"action", "up"}, {"key", "Tab"}, {"code", "Tab"}, {"vk", 9}});
        command({{"op", "input"}, {"type", "key"}, {"action", "down"}, {"key", "Enter"}, {"code", "Enter"}, {"vk", 13}, {"text", "\r"}});
        command({{"op", "input"}, {"type", "key"}, {"action", "up"}, {"key", "Enter"}, {"code", "Enter"}, {"vk", 13}});
        const bool followed = wait([&] { return navs.size() > before && !current().startsWith("https://example.com"); }, 15000);
        if (!followed && !qEnvironmentVariableIsEmpty("KATSODI_PLAYER_SHOTS")) {
            QFile shot(qEnvironmentVariable("KATSODI_PLAYER_SHOTS") + "/after-keys.jpg");
            if (shot.open(QIODevice::WriteOnly))
                shot.write(QByteArray::fromBase64(lastJpeg));
        }
        if (!followed)
            for (const QJsonObject &nav : navs)
                qInfo("nav: %s", qPrintable(nav.value("url").toString()));
        QVERIFY2(followed, "keyboard input did not reach the page");
        qInfo("member keys followed the link to %s", qPrintable(QUrl(current()).host()));

        // This computer's own network is out of reach.
        const QString beforeBlocked = current();
        for (const char *blocked : {"http://127.0.0.1:8787/healthz", "http://192.168.1.1/", "http://localhost/",
                                    "file:///C:/Windows/win.ini", "http://2130706433/"})
            command({{"op", "navigate"}, {"url", blocked}});
        QTest::qWait(3000);
        pumpBrowser();
        QCOMPARE(current(), beforeBlocked);

        // Advertising and pop-under networks are refused as pages too.
        for (const char *ad : {"https://doubleclick.net/", "https://www.popads.net/", "https://ad.doubleclick.net/x"})
            command({{"op", "navigate"}, {"url", ad}});
        QTest::qWait(3000);
        pumpBrowser();
        QCOMPARE(current(), beforeBlocked);

        // Tabs: a new one opens and becomes active; switching back shows the
        // first page again; closing leaves one.
        QList<QJsonArray> tabLists;
        auto pumpTabs = [&] {
            buffer += browser.readAllStandardOutput();
            qsizetype end;
            while ((end = buffer.indexOf('\n')) >= 0) {
                const QJsonObject event = QJsonDocument::fromJson(buffer.left(end)).object();
                buffer.remove(0, end + 1);
                const QString kind = event.value("ev").toString();
                if (kind == "nav")
                    navs.append(event);
                else if (kind == "tabs")
                    tabLists.append(event.value("tabs").toArray());
                else if (kind == "frame")
                    ++frames;
            }
        };
        auto waitTabs = [&](const std::function<bool()> &condition, int ms) {
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                browser.waitForReadyRead(30);
                pumpTabs();
                if (condition())
                    return true;
            }
            return false;
        };
        auto tabsNow = [&] { return tabLists.isEmpty() ? QJsonArray() : tabLists.last(); };
        command({{"op", "newTab"}, {"url", "https://example.org/"}});
        QVERIFY2(waitTabs([&] {
                     const QJsonArray tabs = tabsNow();
                     return tabs.size() == 2 && tabs.at(1).toObject().value("active").toBool()
                            && tabs.at(1).toObject().value("url").toString().startsWith("https://example.org");
                 }, 20000), "the new tab did not open");
        QVERIFY2(waitTabs([&] { return current().startsWith("https://example.org"); }, 10000), "the address bar did not follow the new tab");
        const int firstTab = tabsNow().at(0).toObject().value("id").toInt();
        const int secondTab = tabsNow().at(1).toObject().value("id").toInt();
        command({{"op", "selectTab"}, {"id", firstTab}});
        QVERIFY2(waitTabs([&] { return current() == beforeBlocked; }, 10000), "switching back did not show the first page");
        command({{"op", "closeTab"}, {"id", secondTab}});
        QVERIFY2(waitTabs([&] { return tabsNow().size() == 1; }, 10000), "closing the tab did not remove it");
        qInfo("tabs: opened, switched back to %s, closed", qPrintable(QUrl(current()).host()));

        // Off screen (the host is elsewhere in the app): still painting.
        command({{"op", "visible"}, {"value", false}});
        const int framesBefore = frames;
        command({{"op", "navigate"}, {"url", "https://example.com/?offscreen"}});
        QVERIFY2(wait([&] { return frames > framesBefore + 1; }, 15000), "no frames while off screen");
        qInfo("frames while off screen: %d", frames - framesBefore);

        // The page takes a new shape (the host's stage): frames follow.
        command({{"op", "screencast"}, {"fps", 15}, {"maxWidth", 1680}, {"maxHeight", 720}, {"fixed", true}});
        QSize shape;
        QVERIFY2(wait([&] {
            shape = QImage::fromData(QByteArray::fromBase64(lastJpeg), "JPEG").size();
            return shape == QSize(1680, 720);
        }, 20000), qPrintable(QStringLiteral("frames stayed %1x%2").arg(shape.width()).arg(shape.height())));
        qInfo("new page shape: %dx%d", shape.width(), shape.height());

        // Manual check: KATSODI_PROBE_URL keeps that page open for
        // KATSODI_PROBE_SECONDS (default 60), e.g. to inspect it through
        // DevTools on the port in KATSODI_PROBE_DEVTOOLS.
        if (const QString probe = qEnvironmentVariable("KATSODI_PROBE_URL"); !probe.isEmpty()) {
            command({{"op", "visible"}, {"value", true}});
            command({{"op", "navigate"}, {"url", probe}});
            wait([] { return false; }, 1000 * qEnvironmentVariableIntValue("KATSODI_PROBE_SECONDS")
                                          + (qEnvironmentVariableIsSet("KATSODI_PROBE_SECONDS") ? 0 : 60000));
        }

        timer.restart();
        browser.closeWriteChannel();
        QVERIFY(browser.waitForFinished(5000));
        qInfo("shared browser exited %lld ms after stdin closed", timer.elapsed());
    }

    void refusesUnsupported()
    {
        ++m_generation;
        m_last = {};
        send({{"op", "load"}, {"generation", double(m_generation)}, {"kind", "youtube"},
              {"source", "https://example.com/watch?v=aqz-KE-bpKQ"}, {"controls", true}});
        QVERIFY(waitFor([&] { return m_last.value("error").toString() == "unsupported"; }, 10000));
    }
    void cleanupTestCase()
    {
        QElapsedTimer timer;
        timer.start();
        m_helper.closeWriteChannel();
        const bool finished = m_helper.waitForFinished(15000);
        for (const QByteArray &line : (m_buffer + m_helper.readAllStandardOutput()).split('\n'))
            if (line.contains("closing"))
                qInfo("%s", line.constData());
        QVERIFY2(finished, "helper did not exit when its stdin closed");
        qInfo("helper exited %lld ms after stdin closed", timer.elapsed());
    }
};

QTEST_MAIN(PlayerLive)
#include "tst_player_live.moc"
