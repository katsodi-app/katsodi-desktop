#pragma once

#include <QElapsedTimer>
#include <QMutex>
#include <memory>
#include <QImage>
#include <QList>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QRect>
#include <QUrl>
#include <QVariantList>
#include <QTimer>
#include <QWindow>

namespace katsodi {

/**
 * The shared browser on the presenter's computer: katsodi-player in browser
 * mode, a child window over the stage. It streams the page as JPEG frames
 * (decoded here and handed to the demo's screen-share track) and takes the
 * host's navigation plus other members' input, which ScreenController has
 * already checked against the control list.
 */
class BrowserController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString url READ url NOTIFY navigated)
    Q_PROPERTY(QString title READ title NOTIFY navigated)
    Q_PROPERTY(bool canBack READ canBack NOTIFY navigated)
    Q_PROPERTY(bool canForward READ canForward NOTIFY navigated)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY changed)
    /** The open tabs: [{ id, title, url, active }]. */
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    /** True while a popup covers the stage: the window steps aside. */
    Q_PROPERTY(bool obscured READ obscured WRITE setObscured NOTIFY changed)
public:
    BrowserController(QUrl origin, QString helperPath, QObject *parent = nullptr);
    ~BrowserController() override;

    bool available() const { return !m_helperPath.isEmpty(); }
    bool running() const { return m_helper != nullptr; }
    /** The helper's process id (its browser processes are its children). */
    quint32 processId() const { return m_helper ? quint32(m_helper->processId()) : 0; }
    /** WebView2's browser process (its tree plays the pages' sound), once the helper reports it. */
    quint32 browserProcessId() const { return m_helper ? m_browserProcess : 0; }
    /** What a demo captures for sound: the browser's tree when known, else the helper's. */
    quint32 audioProcessId() const { return browserProcessId() ? browserProcessId() : processId(); }
    QString url() const { return m_url; }
    QString title() const { return m_title; }
    bool canBack() const { return m_canBack; }
    bool canForward() const { return m_canForward; }
    QString errorKey() const { return m_errorKey; }
    QVariantList tabs() const { return m_tabs; }
    bool obscured() const { return m_obscured; }
    void setObscured(bool value);

    /** Starts the helper at a site; frames follow at `fps`, at most `box` big. */
    bool start(QWindow *window, const QString &url, QSize box, int fps);
    void stop();
    void input(const QJsonObject &event);

    // What the address field means: an address, a Google search, or Google.
    static QString resolve(const QString &text);
    Q_INVOKABLE void navigate(const QString &url);
    /**
     * The page's shape follows the host's stage (aspect 5:4 to 21:9) at the
     * chosen number of lines; changes settle for a moment before applying.
     */
    Q_INVOKABLE void fitViewport(qreal width, qreal height);
    /** The page size for an area of that shape at that many lines (≤ 1920 wide). */
    static QSize viewportFor(qreal width, qreal height, int lines);
    Q_INVOKABLE void back();
    Q_INVOKABLE void forward();
    Q_INVOKABLE void reload();
    /** A new tab (empty, or at an address); at most eight. */
    Q_INVOKABLE void newTab(const QString &url = {});
    Q_INVOKABLE void selectTab(int id);
    Q_INVOKABLE void closeTab(int id);
    /** Where the stage wants the browser, in the window's logical pixels. */
    Q_INVOKABLE void setSurface(QWindow *window, qreal x, qreal y, qreal width, qreal height, bool visible);

signals:
    void changed();
    void navigated();
    /** The page was resized: what is published must follow. */
    void viewportChanged(QSize size);
    void tabsChanged();
    void frame(const QImage &image);
    /** The helper ended without being asked (crash or missing runtime). */
    void failed();

private:
    void send(const QJsonObject &command);
    void readEvents();
    void pushGeometry();

    QUrl m_origin;
    QString m_helperPath;
    QProcess *m_helper = nullptr;
    QSize m_viewport, m_wantedViewport;
    int m_lines = 720, m_fps = 30;
    quint32 m_browserProcess = 0;
    QTimer *m_viewportTimer = nullptr;
    QByteArray m_buffer;
    QVariantList m_tabs;
    // JPEG frames are decoded on a pool thread, newest first: one slot, a
    // frame still waiting is replaced by a newer one. Shared with the decode
    // task, which may finish after this controller is gone.
    struct Decoder {
        QMutex mutex;
        QByteArray jpeg;
        bool running = false;
    };
    std::shared_ptr<Decoder> m_decoder = std::make_shared<Decoder>();
    void decode(QByteArray jpeg);
    QList<QByteArray> m_pending; // commands written before the process ran
    QPointer<QWindow> m_window;
    QRect m_surface, m_sentGeometry;
    bool m_surfaceVisible = false, m_obscured = false, m_sentVisible = false;
    QString m_url, m_title, m_errorKey;
    bool m_canBack = false, m_canForward = false;
    QElapsedTimer m_sinceFrame;
};

} // namespace katsodi
