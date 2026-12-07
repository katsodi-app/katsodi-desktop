#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>

#include <functional>

namespace katsodi {

/**
 * Where the provider player runs, as the room and music controllers see it:
 * one JSON object per line in, one per line out (the helper protocol of
 * docs/Features/Native Desktop Client), whatever hosts the page.
 *
 * - Windows: the katsodi-player helper process (WebView2), stdin/stdout.
 * - Linux: Qt WebEngine inside the app (LINUX_APP_SPEC section 9.7), since
 *   Wayland lets no other process draw into our window. It speaks the same
 *   lines, so the controllers and their rules stay the same.
 */
class HelperChannel : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    /** Starts the host. Lines written before it runs are kept and sent once it does. */
    virtual void start(const QStringList &arguments, const QProcessEnvironment &environment) = 0;
    /** Started and not yet ended (a process may still be starting). */
    virtual bool running() const = 0;
    /** Fully up: commands take effect at once. */
    virtual bool active() const { return running(); }
    /** One complete command line, newline included. */
    virtual void write(const QByteArray &line) = 0;
    /** Asks the host to end (the helper's stdin closes); finished() follows. */
    virtual void closeInput() = 0;
    /** Ends a host that did not end when asked; finished() follows. */
    virtual void kill() = 0;
    /** Ends the host now, waiting at most a few seconds (client exit). No signal follows. */
    virtual void stopNow() = 0;
    /**
     * The item the picture belongs to (a Qt Quick item), for hosts that draw
     * inside the scene. The helper process ignores it: its window sits over
     * the stage at the reported geometry.
     */
    virtual void attachItem(QObject *item) { Q_UNUSED(item) }

signals:
    /** Bytes the host printed (any number of lines, maybe a partial one). */
    void output(const QByteArray &bytes);
    void finished();
    void failedToStart();
};

/** Makes a channel for one mode ("", "music" or "service"). */
using HelperFactory = std::function<HelperChannel *(QObject *parent)>;

/** The Windows helper: a QProcess with its stdin/stdout pipes. */
class ProcessChannel : public HelperChannel {
    Q_OBJECT
public:
    ProcessChannel(QString program, QObject *parent = nullptr);

    void start(const QStringList &arguments, const QProcessEnvironment &environment) override;
    bool running() const override { return m_process.state() != QProcess::NotRunning; }
    bool active() const override { return m_process.state() == QProcess::Running; }
    void write(const QByteArray &line) override;
    void closeInput() override { m_process.closeWriteChannel(); }
    void kill() override { m_process.kill(); }
    /** The helper's process id (0 when not running). */
    qint64 processId() const { return m_process.processId(); }
    void stopNow() override;

private:
    QProcess m_process;
};

} // namespace katsodi
