#include "presentation/Updater.h"

#include "infrastructure/api/ApiClient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <cstdio>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>

namespace katsodi {
namespace {
constexpr qint64 maxInstaller = 400ll * 1024 * 1024;
constexpr qint64 maxSignature = 16 * 1024;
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

Updater::Offer Updater::offerFor(const QJsonObject &update, const QString &platform)
{
    const QJsonObject entry = platform.isEmpty()
                                  ? update
                                  : update.value(QLatin1StringView("platforms")).toObject().value(platform).toObject();
    Offer offer;
    const QString version = entry.value(QLatin1StringView("version")).toString();
    const QUrl url(entry.value(QLatin1StringView("url")).toString(), QUrl::StrictMode);
    const QByteArray sha = entry.value(QLatin1StringView("sha256")).toString().toLatin1();
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    if (!versionPattern.match(version).hasMatch() || !allowedSource(url) || !hex.match(QString::fromLatin1(sha)).hasMatch())
        return {};
    if (!platform.isEmpty()) {
        // An AppImage is replaced only with a signed file (decision B-5).
        const QUrl signature(entry.value(QLatin1StringView("signature")).toString(), QUrl::StrictMode);
        if (!allowedSource(signature))
            return {};
        offer.signature = signature;
    }
    offer.version = version;
    offer.url = url;
    offer.sha256 = sha;
    return offer;
}

QString Updater::platformKey()
{
#ifdef Q_OS_WIN
    return {};
#else
    const QString arch = QSysInfo::currentCpuArchitecture() == QLatin1StringView("arm64") ? QStringLiteral("aarch64")
                                                                                          : QStringLiteral("x86_64");
    return QStringLiteral("linux-appimage-") + arch;
#endif
}

QByteArray Updater::releaseKey()
{
    QFile key(QStringLiteral(":/katsodi/platform/release-key.asc"));
    return key.open(QIODevice::ReadOnly) ? key.read(64 * 1024) : QByteArray();
}

bool Updater::signatureVerifies(const QString &file, const QString &signature, const QByteArray &publicKey)
{
#ifdef Q_OS_WIN
    Q_UNUSED(file) Q_UNUSED(signature) Q_UNUSED(publicKey)
    return false; // Windows trusts the SHA-256 from /meta (and Authenticode)
#else
    const QString gpgv = QStandardPaths::findExecutable(QStringLiteral("gpgv"));
    const QString gpg = QStandardPaths::findExecutable(QStringLiteral("gpg"));
    if (publicKey.isEmpty() || gpgv.isEmpty() || gpg.isEmpty())
        return false;
    // A throwaway keyring holding only our key: the person's own keys and
    // trust settings never count.
    QTemporaryDir home;
    if (!home.isValid())
        return false;
    QFile::setPermissions(home.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString keyring = home.filePath(QStringLiteral("release.gpg"));
    QProcess import;
    import.start(gpg, {QStringLiteral("--homedir"), home.path(), QStringLiteral("--batch"), QStringLiteral("--quiet"),
                       QStringLiteral("--no-default-keyring"), QStringLiteral("--keyring"), keyring,
                       QStringLiteral("--import")});
    if (!import.waitForStarted(5000))
        return false;
    import.write(publicKey);
    import.closeWriteChannel();
    if (!import.waitForFinished(15000) || import.exitStatus() != QProcess::NormalExit || import.exitCode() != 0)
        return false;
    QProcess verify;
    verify.start(gpgv, {QStringLiteral("--homedir"), home.path(), QStringLiteral("--keyring"), keyring, signature, file});
    return verify.waitForFinished(60000) && verify.exitStatus() == QProcess::NormalExit && verify.exitCode() == 0;
#endif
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
        const Offer offer = offerFor(body.value(QLatin1StringView("update")).toObject(), platformKey());
        if (!offer.valid() || !newer(offer.version, m_current)) {
            setState(QStringLiteral("current"));
            return;
        }
        m_version = offer.version;
        m_url = offer.url;
        m_sha256 = offer.sha256;
        m_signature = offer.signature;
        setState(QStringLiteral("available"));
    });
}

void Updater::install()
{
    if (m_state != QLatin1StringView("available") && m_state != QLatin1StringView("error"))
        return;
    if (!m_canInstall || m_url.isEmpty())
        return;
#ifndef Q_OS_WIN
    installAppImage();
    return;
#endif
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

void Updater::download(const QUrl &url, const QString &path, qint64 limit, std::function<void(bool)> done)
{
    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done(false);
        return;
    }
    m_hash.reset();
    m_received = 0;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KatsodiDesktop/%1").arg(m_current));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setMaximumRedirectsAllowed(5);
    request.setTransferTimeout(60000);
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::redirected, this, [this](const QUrl &next) {
        if (allowedSource(next))
            emit m_reply->redirectAllowed();
        else
            m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::readyRead, this, [this, limit] {
        const QByteArray chunk = m_reply->readAll();
        m_received += chunk.size();
        if (m_received > limit) {
            m_reply->abort();
            return;
        }
        m_hash.addData(chunk);
        m_file.write(chunk);
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this, limit](qint64 got, qint64 total) {
        if (limit == maxInstaller) {
            m_progress = total > 0 ? double(got) / double(total) : 0;
            emit changed();
        }
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, limit, done = std::move(done)] {
        m_reply->deleteLater();
        const bool ok = m_reply->error() == QNetworkReply::NoError && m_received > 0 && m_received <= limit;
        m_file.close();
        if (!ok)
            m_file.remove();
        done(ok);
    });
}

/**
 * AppImage (LINUX_APP_SPEC 10.4): download to $XDG_CACHE_HOME/katsodi-update,
 * check the SHA-256 and the release signature, copy it beside the running
 * AppImage, rename it over the old file in one step, start it and quit.
 */
void Updater::installAppImage()
{
    const QString target = qEnvironmentVariable("APPIMAGE");
    if (target.isEmpty() || !QFileInfo(QFileInfo(target).absolutePath()).isWritable()) {
        setState(QStringLiteral("error"), QStringLiteral("linuxUpdateManual"));
        return;
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                           + QStringLiteral("/katsodi-update");
    QDir().mkpath(folder);
    const QString image = QDir(folder).filePath(QStringLiteral("Katsodi-%1.AppImage").arg(m_version));
    const QString signature = image + QStringLiteral(".sig");
    m_progress = 0;
    setState(QStringLiteral("downloading"));
    download(m_url, image, maxInstaller, [this, image, signature, target](bool ok) {
        if (!ok) {
            setState(QStringLiteral("error"), QStringLiteral("updateDownloadFailed"));
            return;
        }
        if (m_hash.result().toHex() != m_sha256) {
            QFile::remove(image);
            setState(QStringLiteral("error"), QStringLiteral("updateChecksum"));
            return;
        }
        download(m_signature, signature, maxSignature, [this, image, signature, target](bool got) {
            const bool trusted = got && signatureVerifies(image, signature, releaseKey());
            QFile::remove(signature);
            if (!trusted) {
                QFile::remove(image);
                setState(QStringLiteral("error"), QStringLiteral("updateChecksum"));
                return;
            }
            // Beside the old file first (same file system), then one rename.
            const QString next = QFileInfo(target).absolutePath() + QStringLiteral("/.Katsodi-update.AppImage");
            QFile::remove(next);
            if (!QFile::copy(image, next)
                || !QFile::setPermissions(next, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup
                                                    | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther)
                || ::rename(QFile::encodeName(next).constData(), QFile::encodeName(target).constData()) != 0) {
                QFile::remove(next);
                QFile::remove(image);
                setState(QStringLiteral("error"), QStringLiteral("updateStartFailed"));
                return;
            }
            QFile::remove(image);
            m_progress = 1;
            setState(QStringLiteral("installing"));
            // The new version starts without our AppImage's environment.
            QProcess process;
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            for (const char *name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH",
                                     "QML2_IMPORT_PATH", "QTWEBENGINEPROCESS_PATH"})
                environment.remove(QString::fromLatin1(name));
            process.setProcessEnvironment(environment);
            process.setProgram(target);
            if (!process.startDetached()) {
                setState(QStringLiteral("error"), QStringLiteral("updateStartFailed"));
                return;
            }
            QCoreApplication::quit();
        });
    });
}

} // namespace katsodi
