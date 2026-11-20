#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <QObject>
#include <QPointer>
#include <QUrl>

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

signals:
    void changed();

private:
    void setState(const QString &state, const QString &errorKey = {});
    void finishDownload();

    ApiClient *m_api;
    QString m_current, m_state = QStringLiteral("idle"), m_version, m_errorKey;
    QUrl m_url;
    QByteArray m_sha256;
    double m_progress = 0;
    bool m_canInstall;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
};

} // namespace katsodi
