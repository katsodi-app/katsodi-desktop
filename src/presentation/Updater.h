#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <QObject>
#include <QPointer>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace katsodi {

class ApiClient;

/**
 * Updates of the desktop app. The server's /meta says which installer is
 * newest (version, https address on GitHub or katsodi.watch, SHA-256; set by
 * the owner at release). The app downloads it only from those hosts (GitHub
 * redirects to its download hosts), checks the SHA-256 and size, then runs
 * it silently and quits; the installer starts the new version. Nothing is
 * downloaded without the person pressing Update. Development builds only
 * report what is available.
 */
class Updater : public QObject {
    Q_OBJECT
    /** idle, checking, current, available, downloading, ready, installing, error */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY changed)
    Q_PROPERTY(bool canInstall READ canInstall CONSTANT)
public:
    Updater(ApiClient *api, const QString &currentVersion, bool canInstall, QObject *parent = nullptr);

    QString state() const { return m_state; }
    QString version() const { return m_version; }
    QString currentVersion() const { return m_current; }
    double progress() const { return m_progress; }
    QString errorKey() const { return m_errorKey; }
    bool canInstall() const { return m_canInstall; }

    Q_INVOKABLE void check();
    /** Downloads, verifies and runs the offered installer. */
    Q_INVOKABLE void install();

    /** x.y.z comparison: is `offered` newer than `current`? */
    static bool newer(const QString &offered, const QString &current);
    /** Hosts an installer may come from, redirects included. */
    static bool allowedSource(const QUrl &url);

    /** What /meta offers this build: version, address, SHA-256 and (AppImage) signature. */
    struct Offer {
        QString version;
        QUrl url;
        QByteArray sha256;
        QUrl signature;
        bool valid() const { return !version.isEmpty(); }
    };
    /**
     * Reads `update` for one platform: "" for the Windows installer (the
     * top-level fields old clients read), or a key of update.platforms such
     * as "linux-appimage-x86_64" (decision A-11). Invalid when anything is
     * missing, malformed or from a host outside allowedSource.
     */
    static Offer offerFor(const QJsonObject &update, const QString &platform);
    /** This build's key: "" on Windows, linux-appimage-<arch> on Linux. */
    static QString platformKey();
    /**
     * Linux: checks a detached OpenPGP signature with gpgv against the
     * release key compiled into the app (decision B-5). False without a key,
     * without gpgv, or for any signature that does not verify.
     */
    static bool signatureVerifies(const QString &file, const QString &signature, const QByteArray &publicKey);
    /** The release key compiled in (empty when the build has none). */
    static QByteArray releaseKey();

signals:
    void changed();

private:
    void setState(const QString &state, const QString &errorKey = {});
    void finishDownload();
    void download(const QUrl &url, const QString &path, qint64 limit, std::function<void(bool)> done);
    void installAppImage();

    ApiClient *m_api;
    QString m_current, m_state = QStringLiteral("idle"), m_version, m_errorKey;
    QUrl m_url;
    QByteArray m_sha256;
    QUrl m_signature;
    double m_progress = 0;
    bool m_canInstall;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
};

} // namespace katsodi
