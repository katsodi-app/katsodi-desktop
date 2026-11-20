#include "presentation/Updater.h"

#include "infrastructure/api/ApiClient.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>

namespace katsodi {
namespace {
constexpr qint64 maxInstaller = 400ll * 1024 * 1024;
const QRegularExpression versionPattern(QStringLiteral(R"(^(\d{1,4})\.(\d{1,4})\.(\d{1,6})$)"));
} // namespace

Updater::Updater(ApiClient *api, const QString &currentVersion, bool canInstall, QObject *parent)
    : QObject(parent), m_api(api), m_current(currentVersion), m_canInstall(canInstall)
{
}

bool Updater::newer(const QString &offered, const QString &current)
{
    const auto a = versionPattern.match(offered), b = versionPattern.match(current);
    if (!a.hasMatch() || !b.hasMatch())
        return false;
    for (int i = 1; i <= 3; ++i) {
        const qint64 x = a.captured(i).toLongLong(), y = b.captured(i).toLongLong();
        if (x != y)
            return x > y;
    }
    return false;
}

bool Updater::allowedSource(const QUrl &url)
{
    if (url.scheme() != QLatin1StringView("https") || !url.userInfo().isEmpty())
        return false;
    const QString host = url.host().toLower();
    return host == QLatin1StringView("katsodi.watch")
           || (host == QLatin1StringView("github.com") && url.path().startsWith(QLatin1StringView("/katsodi-app/")))
           // Where GitHub serves release files from.
           || host == QLatin1StringView("objects.githubusercontent.com")
           || host == QLatin1StringView("release-assets.githubusercontent.com");
}

void Updater::setState(const QString &state, const QString &errorKey)
{
    m_state = state;
    m_errorKey = errorKey;
    emit changed();
}

void Updater::check()
{
    if (m_state == QLatin1StringView("checking") || m_state == QLatin1StringView("downloading")
        || m_state == QLatin1StringView("installing"))
        return;
    setState(QStringLiteral("checking"));
    m_api->getPublic(QStringLiteral("/api/native/v1/meta"), this, [this](const QJsonObject &body, const ApiError *error) {
        if (error) {
            setState(QStringLiteral("error"), QStringLiteral("updateCheckFailed"));
            return;
        }
        const QJsonObject update = body.value(QLatin1StringView("update")).toObject();
        const QString version = update.value(QLatin1StringView("version")).toString();
        const QUrl url(update.value(QLatin1StringView("url")).toString(), QUrl::StrictMode);
        const QByteArray sha = update.value(QLatin1StringView("sha256")).toString().toLatin1();
        static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
        if (!newer(version, m_current) || !allowedSource(url) || !hex.match(QString::fromLatin1(sha)).hasMatch()) {
            setState(QStringLiteral("current"));
            return;
        }
        m_version = version;
        m_url = url;
        m_sha256 = sha;
        setState(QStringLiteral("available"));
    });
}

void Updater::install()
{
    if (m_state != QLatin1StringView("available") && m_state != QLatin1StringView("error"))
        return;
    if (!m_canInstall || m_url.isEmpty())
        return;
    const QString folder = QDir::temp().filePath(QStringLiteral("katsodi-update"));
    QDir().mkpath(folder);
    m_file.close();
    m_file.setFileName(QDir(folder).filePath(QStringLiteral("Katsodi-Setup-%1.exe").arg(m_version)));
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setState(QStringLiteral("error"), QStringLiteral("updateDownloadFailed"));
        return;
    }
    m_hash.reset();
    m_received = 0;
    m_progress = 0;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(m_url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KatsodiDesktop/%1").arg(m_current));
    // Each redirect is checked against the allowed hosts before it is followed.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setMaximumRedirectsAllowed(5);
    request.setTransferTimeout(60000);
    m_reply = m_network->get(request);
    setState(QStringLiteral("downloading"));
    connect(m_reply, &QNetworkReply::redirected, this, [this](const QUrl &next) {
        if (allowedSource(next))
            emit m_reply->redirectAllowed();
        else
            m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        const QByteArray chunk = m_reply->readAll();
        m_received += chunk.size();
        if (m_received > maxInstaller) {
            m_reply->abort();
            return;
        }
        m_hash.addData(chunk);
        m_file.write(chunk);
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        m_progress = total > 0 ? double(got) / double(total) : 0;
        emit changed();
    });
    connect(m_reply, &QNetworkReply::finished, this, &Updater::finishDownload);
}

void Updater::finishDownload()
{
    m_reply->deleteLater();
    const bool ok = m_reply->error() == QNetworkReply::NoError && m_received > 0 && m_received <= maxInstaller;
    m_file.close();
    if (!ok) {
        m_file.remove();
        setState(QStringLiteral("error"), QStringLiteral("updateDownloadFailed"));
        return;
    }
    // Only the file the server vouched for is ever run.
    if (m_hash.result().toHex() != m_sha256) {
        m_file.remove();
        setState(QStringLiteral("error"), QStringLiteral("updateChecksum"));
        return;
    }
    m_progress = 1;
    setState(QStringLiteral("installing"));
    // The installer closes this app, replaces it and starts the new version.
    const bool started = QProcess::startDetached(
        m_file.fileName(), {QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"),
                            QStringLiteral("/CLOSEAPPLICATIONS")});
    if (!started) {
        setState(QStringLiteral("error"), QStringLiteral("updateStartFailed"));
        return;
    }
    QCoreApplication::quit();
}

} // namespace katsodi
