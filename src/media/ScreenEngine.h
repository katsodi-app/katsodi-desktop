#pragma once
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <vector>

class QVideoSink;

namespace katsodi {

/**
 * The media side of a link demo (screen sharing), independent of the SDK:
 * one connection to the room's demo SFU room, at most one published screen
 * and the presenter's screen received for display. Every method returns at
 * once; results arrive as queued signals. `generation` identifies one
 * connection attempt, so stale events can be dropped.
 */
class ScreenEngine : public QObject {
    Q_OBJECT
public:
    enum class Ended { Network, Client, Removed };
    Q_ENUM(Ended)

    using QObject::QObject;
    virtual bool available() const = 0;
    virtual void connectRoom(quint64 generation, const QString &url, const QString &token) = 0;
    /** Leaves the demo room, stops publishing and releases decoded frames. */
    virtual void disconnectRoom() = 0;
    /** Publishes a screen-share track with a fixed size; frames follow. */
    /** smooth: under pressure keep the frame rate and lower the resolution
     *  (moving pictures: a browser, a video); otherwise balance both. */
    virtual void startPublishing(QSize size, int framesPerSecond, int maxBitrate, bool smooth) = 0;
    /** One captured frame (any size: fitted into the published size). Dropped while busy. */
    virtual void pushFrame(const QImage &frame) = 0;
    /** A host's pause: the track stays published but sends nothing. */
    virtual void setPaused(bool paused) = 0;
    virtual void stopPublishing() = 0;
    /** Where the presenter's received screen is shown (may be null). */
    virtual void setVideoSink(QVideoSink *sink) = 0;
    /**
     * A small message to one participant or, with an empty destination, to
     * everyone. Topics: "katsodi-cobrowse" (the shared browser, at most
     * 4 KiB) and "demo" (drawing, the website's protocol, at most 15 KiB).
     * The token must allow data.
     */
    virtual void publishData(const QByteArray &payload, bool reliable, const QString &destination,
                             const QString &topic = QStringLiteral("katsodi-cobrowse")) = 0;
    /** Publishes the shared window's or browser's sound (48 kHz stereo). */
    virtual void startAudio() = 0;
    /** 20 ms of 48 kHz stereo 16-bit PCM; thread-safe. */
    virtual void pushAudio(std::vector<std::int16_t> &&chunk) = 0;
    virtual void stopAudio() = 0;
    /** Viewer: mute the received demo sound (e.g. while deafened). */
    virtual void setRemoteAudioMuted(bool muted) = 0;

signals:
    void connected(quint64 generation);
    void connectFailed(quint64 generation);
    void ended(quint64 generation, katsodi::ScreenEngine::Ended reason);
    /** Whether a remote screen is being received. */
    void remoteScreenChanged(bool present, QSize size);
    /** The received screen track's name (the Android app names its own "demo-phone"). */
    void remoteScreenNamed(const QString &name);
    void publishingChanged(bool publishing);
    void publishFailed();
    /** A message from a participant on one of the two topics above. */
    void dataReceived(const QString &identity, const QByteArray &payload, const QString &topic);
    /** Someone joined the demo room (the presenter sends them the drawing). */
    void participantJoined(const QString &identity);
    /** Whether the presenter's sound is being received and played. */
    void remoteAudioChanged(bool present);
};

/** Builds without the LiveKit SDK: screen sharing is shown as unavailable. */
class NullScreenEngine final : public ScreenEngine {
    Q_OBJECT
public:
    using ScreenEngine::ScreenEngine;
    bool available() const override { return false; }
    void connectRoom(quint64 generation, const QString &, const QString &) override { emit connectFailed(generation); }
    void disconnectRoom() override {}
    void startPublishing(QSize, int, int, bool) override { emit publishFailed(); }
    void pushFrame(const QImage &) override {}
    void setPaused(bool) override {}
    void stopPublishing() override {}
    void setVideoSink(QVideoSink *) override {}
    void publishData(const QByteArray &, bool, const QString &, const QString &) override {}
    void startAudio() override {}
    void pushAudio(std::vector<std::int16_t> &&) override {}
    void stopAudio() override {}
    void setRemoteAudioMuted(bool) override {}
};

} // namespace katsodi
