#include "updater.h"

#include "i18n.h"
#include "netzac_version.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QVersionNumber>

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

constexpr int kStartupDelayMs = 5000;
constexpr qint64 kMaxLogBytes = 512 * 1024;
const QLatin1String kSettingsOrg("zacos9");
const QLatin1String kSettingsApp("netzac");
const QLatin1String kLastCheckKey("updater/lastUpdateCheck");
const QLatin1String kLastDebVersionKey("updater/lastSyncedDebVersion");

#if defined(Q_OS_WIN)
QString stripLeadingVersionPrefix(const QString &raw)
{
    QString clean = raw.trimmed();
    while (clean.startsWith(QLatin1Char('v')) || clean.startsWith(QLatin1Char('V')))
        clean.remove(0, 1);
    return clean;
}
#endif

bool isDueForDailyCheck(qint64 nowEpochSecs)
{
    QSettings settings(kSettingsOrg, kSettingsApp);
    const qint64 last = settings.value(kLastCheckKey, 0).toLongLong();
    if (last <= 0 || last > nowEpochSecs)
        return true;
    return (nowEpochSecs - last) >= UpdateManager::kCheckIntervalSeconds;
}

void recordLastUpdateCheck(qint64 epochSecs)
{
    QSettings settings(kSettingsOrg, kSettingsApp);
    settings.setValue(kLastCheckKey, epochSecs);
}

}  // namespace

UpdateManager *UpdateManager::instance()
{
    static UpdateManager *s_instance = nullptr;
    if (!s_instance)
        s_instance = new UpdateManager(qApp);
    return s_instance;
}

UpdateManager::UpdateManager(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    m_startupTimer.setSingleShot(true);
    m_startupTimer.setInterval(kStartupDelayMs);
    connect(&m_startupTimer, &QTimer::timeout, this, &UpdateManager::performStartupCheck);

    m_dailyTimer.setSingleShot(false);
    m_dailyTimer.setInterval(int(kCheckIntervalSeconds * 1000));
    connect(&m_dailyTimer, &QTimer::timeout, this, [this]() {
        checkIfDue(false);
    });
}

void UpdateManager::start()
{
    if (!m_startupTimer.isActive())
        m_startupTimer.start();
    if (!m_dailyTimer.isActive())
        m_dailyTimer.start();
}

void UpdateManager::checkNow(bool interactive)
{
    runPlatformUpdateCheck(interactive, QString());
}

void UpdateManager::performStartupCheck()
{
#if defined(Q_OS_LINUX)
    if (!isRunningInFlatpak())
        return;
    probeHostDebVersionAndCheck(false);
#else
    checkIfDue(false);
#endif
}

void UpdateManager::checkIfDue(bool interactive)
{
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    if (!interactive && !isDueForDailyCheck(nowSecs))
        return;
    runPlatformUpdateCheck(interactive, QString());
}

void UpdateManager::runPlatformUpdateCheck(bool interactive, const QString &forcedDebVersion)
{
#if defined(Q_OS_WIN)
    Q_UNUSED(forcedDebVersion);
    checkWindowsRelease(interactive);
#elif defined(Q_OS_LINUX)
    Q_UNUSED(interactive);
    if (!isRunningInFlatpak())
        return;
    if (m_checkInFlight)
        return;
    m_checkInFlight = true;
    const QString preferred = preferredFlatpakScopeFromInfo();
    probeFlatpakScopeAndUpdate(preferred, forcedDebVersion);
#else
    Q_UNUSED(forcedDebVersion);
    emit noUpdateAvailable(interactive);
#endif
}

void UpdateManager::appendLog(const QString &line) const
{
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataDir.isEmpty())
        return;
    QDir dir(dataDir);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));
    const QString logPath = dir.filePath(QStringLiteral("updater.log"));
    const QFileInfo fi(logPath);
    QIODevice::OpenMode mode = QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text;
    if (fi.exists() && fi.size() > kMaxLogBytes)
        mode = QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text;
    QFile file(logPath);
    if (!file.open(mode))
        return;
    QTextStream out(&file);
    out << QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
        << QLatin1Char(' ') << line << QLatin1Char('\n');
}

#if defined(Q_OS_WIN)

void UpdateManager::checkWindowsRelease(bool interactive)
{
    if (m_checkInFlight)
        return;
    m_checkInFlight = true;

    const QUrl apiUrl(QStringLiteral("https://api.github.com/repos/%1/%2/releases/latest")
                          .arg(QStringLiteral(NETZAC_GITHUB_OWNER), QStringLiteral(NETZAC_GITHUB_REPO)));
    QNetworkRequest req(apiUrl);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", QByteArray("NetZac/") + QByteArray(NETZAC_VERSION));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, interactive]() {
        m_checkInFlight = false;
        reply->deleteLater();

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (httpStatus > 0)
            recordLastUpdateCheck(QDateTime::currentSecsSinceEpoch());

        if (reply->error() != QNetworkReply::NoError || httpStatus != 200) {
            const QString err = reply->errorString();
            appendLog(QStringLiteral("Windows update check failed (HTTP %1): %2")
                          .arg(httpStatus)
                          .arg(err));
            emit checkFailed(err, interactive);
            return;
        }

        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            const QString err = ztr("Invalid update metadata received.");
            emit checkFailed(err, interactive);
            return;
        }

        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("draft")).toBool() || root.value(QStringLiteral("prerelease")).toBool()) {
            emit noUpdateAvailable(interactive);
            return;
        }

        const QString tagName = root.value(QStringLiteral("tag_name")).toString().trimmed();
        const QString remoteVersionStr = stripLeadingVersionPrefix(tagName);
        const QString currentVersionStr = stripLeadingVersionPrefix(QStringLiteral(NETZAC_VERSION));

        const QVersionNumber remoteVer = QVersionNumber::fromString(remoteVersionStr);
        const QVersionNumber currentVer = QVersionNumber::fromString(currentVersionStr);
        if (remoteVer.isNull() || currentVer.isNull()) {
            emit noUpdateAvailable(interactive);
            return;
        }
        if (QVersionNumber::compare(remoteVer, currentVer) <= 0) {
            emit noUpdateAvailable(interactive);
            return;
        }

        static const QRegularExpression kWinInstallerRx(
            QStringLiteral("^zacos9-netzac_.*_windows-x64-setup\\.exe$"),
            QRegularExpression::CaseInsensitiveOption);

        UpdateInfo info;
        info.rawVersion = remoteVersionStr;
        info.versionDisplay = QLatin1Char('v') + remoteVersionStr;
        info.releaseNotes = root.value(QStringLiteral("body")).toString().trimmed();

        const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
        for (const QJsonValue &val : assets) {
            const QJsonObject asset = val.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString().trimmed();
            const QString urlStr = asset.value(QStringLiteral("browser_download_url")).toString().trimmed();
            const QUrl dlUrl(urlStr);
            if (!dlUrl.isValid() || dlUrl.scheme() != QLatin1String("https"))
                continue;
            if (kWinInstallerRx.match(name).hasMatch()) {
                info.installerName = name;
                info.installerUrl = dlUrl;
                info.installerSize = asset.value(QStringLiteral("size")).toInteger(0);
                break;
            }
        }

        if (info.installerName.isEmpty() || !info.installerUrl.isValid()) {
            emit noUpdateAvailable(interactive);
            return;
        }

        const QString expectedChecksumName = info.installerName + QStringLiteral(".sha256");
        for (const QJsonValue &val : assets) {
            const QJsonObject asset = val.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString().trimmed();
            if (name.compare(expectedChecksumName, Qt::CaseInsensitive) != 0)
                continue;
            const QUrl csUrl(asset.value(QStringLiteral("browser_download_url")).toString().trimmed());
            if (csUrl.isValid() && csUrl.scheme() == QLatin1String("https")) {
                info.checksumUrl = csUrl;
                break;
            }
        }

        emit updateAvailable(info);
    });
}

void UpdateManager::startDownload(const UpdateInfo &info)
{
    if (m_downloadInFlight)
        return;
    if (!info.installerUrl.isValid() || info.installerName.isEmpty()) {
        emit downloadFailed(ztr("The update installer URL is invalid."));
        return;
    }

    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (tempDir.isEmpty()) {
        emit downloadFailed(ztr("Could not locate the temporary downloads folder."));
        return;
    }
    QDir dir(tempDir);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));

    m_activeDownloadInfo = info;
    m_targetPath = dir.filePath(info.installerName);
    m_partPath = m_targetPath + QStringLiteral(".part");

    QFile::remove(m_partPath);
    QFile::remove(m_targetPath);

    m_partFile = new QFile(m_partPath, this);
    if (!m_partFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = ztr("Could not write to temporary file: %1").arg(m_partFile->errorString());
        delete m_partFile;
        m_partFile = nullptr;
        emit downloadFailed(err);
        return;
    }

    m_downloadInFlight = true;
    emit downloadStatusChanged(ztr("Downloading %1...").arg(info.installerName));

    QNetworkRequest req(info.installerUrl);
    req.setRawHeader("User-Agent", QByteArray("NetZac/") + QByteArray(NETZAC_VERSION));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(60000);

    m_downloadReply = m_nam->get(req);
    connect(m_downloadReply, &QNetworkReply::readyRead, this, [this]() {
        if (!m_downloadReply || !m_partFile)
            return;
        const QByteArray chunk = m_downloadReply->readAll();
        if (!chunk.isEmpty()) {
            if (m_partFile->write(chunk) != chunk.size()) {
                const QString err = m_partFile->errorString();
                if (m_downloadReply)
                    m_downloadReply->abort();
                finishDownloadFailure(ztr("Failed writing installer to disk: %1").arg(err));
            }
        }
    });
    connect(m_downloadReply, &QNetworkReply::downloadProgress, this, [this](qint64 recv, qint64 total) {
        const qint64 effectiveTotal = total > 0 ? total : m_activeDownloadInfo.installerSize;
        emit downloadProgress(recv, effectiveTotal);
    });
    connect(m_downloadReply, &QNetworkReply::finished, this, [this]() {
        QNetworkReply *reply = m_downloadReply.data();
        m_downloadReply = nullptr;
        if (!reply)
            return;
        reply->deleteLater();

        if (!m_downloadInFlight)
            return;

        if (m_partFile) {
            const QByteArray tail = reply->readAll();
            if (!tail.isEmpty())
                m_partFile->write(tail);
            m_partFile->flush();
            m_partFile->close();
            delete m_partFile;
            m_partFile = nullptr;
        }

        if (reply->error() != QNetworkReply::NoError) {
            finishDownloadFailure(reply->errorString());
            return;
        }

        const QFileInfo partInfo(m_partPath);
        if (!partInfo.exists() || partInfo.size() <= 0) {
            finishDownloadFailure(ztr("Downloaded installer file is empty."));
            return;
        }

        QFile::remove(m_targetPath);
        if (!QFile::rename(m_partPath, m_targetPath)) {
            finishDownloadFailure(ztr("Could not finalize downloaded installer file."));
            return;
        }

        verifyDownloadedInstaller(m_targetPath);
    });
}

void UpdateManager::verifyDownloadedInstaller(const QString &finalPath)
{
    const QFileInfo fi(finalPath);
    if (!fi.exists() || fi.size() <= 0) {
        finishDownloadFailure(ztr("Downloaded installer file is missing or empty."));
        return;
    }

    if (!m_activeDownloadInfo.checksumUrl.isValid()) {
        m_downloadInFlight = false;
        emit downloadFinished(finalPath);
        return;
    }

    emit downloadStatusChanged(ztr("Verifying SHA-256 checksum..."));
    QNetworkRequest req(m_activeDownloadInfo.checksumUrl);
    req.setRawHeader("User-Agent", QByteArray("NetZac/") + QByteArray(NETZAC_VERSION));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    m_checksumReply = m_nam->get(req);
    connect(m_checksumReply, &QNetworkReply::finished, this, [this, finalPath]() {
        QNetworkReply *reply = m_checksumReply.data();
        m_checksumReply = nullptr;
        if (!reply)
            return;
        reply->deleteLater();

        if (!m_downloadInFlight)
            return;

        if (reply->error() != QNetworkReply::NoError) {
            finishDownloadFailure(ztr("Could not download checksum file: %1").arg(reply->errorString()));
            return;
        }

        const QString csText = QString::fromUtf8(reply->readAll()).trimmed();
        static const QRegularExpression kSha256Rx(QStringLiteral("^([0-9a-fA-F]{64})(?:\\s|$)"));
        const QRegularExpressionMatch match = kSha256Rx.match(csText);
        if (!match.hasMatch()) {
            finishDownloadFailure(ztr("Release checksum file has an unexpected format."));
            return;
        }
        const QString expectedHash = match.captured(1).toLower();

        QFile installerFile(finalPath);
        if (!installerFile.open(QIODevice::ReadOnly)) {
            finishDownloadFailure(ztr("Could not open downloaded installer for verification."));
            return;
        }

        QCryptographicHash hasher(QCryptographicHash::Sha256);
        char buf[65536];
        while (!installerFile.atEnd()) {
            const qint64 n = installerFile.read(buf, sizeof(buf));
            if (n < 0) {
                finishDownloadFailure(ztr("Failed reading installer during checksum verification."));
                return;
            }
            if (n > 0)
                hasher.addData(QByteArrayView(buf, n));
        }

        const QString actualHash = QString::fromLatin1(hasher.result().toHex()).toLower();
        if (actualHash != expectedHash) {
            finishDownloadFailure(ztr("Installer SHA-256 verification failed."));
            return;
        }

        m_downloadInFlight = false;
        emit downloadFinished(finalPath);
    });
}

void UpdateManager::finishDownloadFailure(const QString &error)
{
    m_downloadInFlight = false;
    if (m_partFile) {
        m_partFile->close();
        delete m_partFile;
        m_partFile = nullptr;
    }
    if (!m_partPath.isEmpty())
        QFile::remove(m_partPath);
    if (!m_targetPath.isEmpty())
        QFile::remove(m_targetPath);
    emit downloadFailed(error);
}

void UpdateManager::cancelDownload()
{
    const bool wasActive = m_downloadInFlight;
    m_downloadInFlight = false;
    if (m_downloadReply) {
        m_downloadReply->abort();
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }
    if (m_checksumReply) {
        m_checksumReply->abort();
        m_checksumReply->deleteLater();
        m_checksumReply = nullptr;
    }
    if (m_partFile) {
        m_partFile->close();
        delete m_partFile;
        m_partFile = nullptr;
    }
    if (!m_partPath.isEmpty())
        QFile::remove(m_partPath);
    if (!m_targetPath.isEmpty())
        QFile::remove(m_targetPath);
    if (wasActive)
        emit downloadFailed(ztr("Update download cancelled."));
}

bool UpdateManager::launchWindowsInstallerAndQuit(const QString &installerPath, QString *errorOut)
{
    const QFileInfo fi(installerPath);
    if (!fi.exists() || fi.size() <= 0) {
        if (errorOut)
            *errorOut = ztr("The installer file could not be found.");
        return false;
    }

    const std::wstring nativePath = QDir::toNativeSeparators(fi.absoluteFilePath()).toStdWString();
    const HINSTANCE rc = ::ShellExecuteW(
        nullptr,
        L"open",
        nativePath.c_str(),
        nullptr,
        nullptr,
        SW_SHOWNORMAL);
    const qintptr code = reinterpret_cast<qintptr>(rc);
    if (code <= 32) {
        if (errorOut) {
            *errorOut = ztr("Windows could not launch the installer (error code %1).")
                            .arg(QString::number(code));
        }
        return false;
    }

    QCoreApplication::quit();
    return true;
}

#else

void UpdateManager::startDownload(const UpdateInfo &) {}
void UpdateManager::cancelDownload() {}

bool UpdateManager::launchWindowsInstallerAndQuit(const QString &, QString *errorOut)
{
    if (errorOut)
        *errorOut = ztr("Windows installer handoff is only supported on Windows.");
    return false;
}

#endif

#if defined(Q_OS_LINUX)

bool UpdateManager::isRunningInFlatpak()
{
    return QFileInfo::exists(QStringLiteral("/.flatpak-info"));
}

QString UpdateManager::preferredFlatpakScopeFromInfo()
{
    QFile file(QStringLiteral("/.flatpak-info"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith(QLatin1String("app-path="))) {
                const QString path = line.mid(9);
                if (path.contains(QLatin1String("/.local/share/flatpak/")))
                    return QStringLiteral("--user");
                if (path.startsWith(QLatin1String("/var/lib/flatpak/")))
                    return QStringLiteral("--system");
            }
        }
    }
    return QStringLiteral("--user");
}

QString UpdateManager::readHostDebVersionDirect()
{
    QFile file(QStringLiteral(NETZAC_DEB_VERSION_FLATPAK_PATH));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(file.readAll()).trimmed();
}

void UpdateManager::probeHostDebVersionAndCheck(bool interactive)
{
    const QString directDebVersion = readHostDebVersionDirect();
    if (!directDebVersion.isEmpty()) {
        QSettings settings(kSettingsOrg, kSettingsApp);
        const QString lastSynced = settings.value(kLastDebVersionKey).toString().trimmed();
        if (directDebVersion != lastSynced) {
            appendLog(QStringLiteral("Detected .deb version change (%1 -> %2); forcing Flatpak update.")
                          .arg(lastSynced.isEmpty() ? QStringLiteral("<none>") : lastSynced, directDebVersion));
            runPlatformUpdateCheck(interactive, directDebVersion);
            return;
        }
        checkIfDue(interactive);
        return;
    }

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc, interactive](int exitCode, QProcess::ExitStatus status) {
        const QString hostVersion = (status == QProcess::NormalExit && exitCode == 0)
            ? QString::fromUtf8(proc->readAllStandardOutput()).trimmed()
            : QString();
        proc->deleteLater();

        if (!hostVersion.isEmpty()) {
            QSettings settings(kSettingsOrg, kSettingsApp);
            const QString lastSynced = settings.value(kLastDebVersionKey).toString().trimmed();
            if (hostVersion != lastSynced) {
                appendLog(QStringLiteral("Detected host .deb version change (%1 -> %2); forcing Flatpak update.")
                              .arg(lastSynced.isEmpty() ? QStringLiteral("<none>") : lastSynced, hostVersion));
                runPlatformUpdateCheck(interactive, hostVersion);
                return;
            }
        }
        checkIfDue(interactive);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, interactive](QProcess::ProcessError) {
        proc->deleteLater();
        checkIfDue(interactive);
    });
    proc->start(
        QStringLiteral("flatpak-spawn"),
        {QStringLiteral("--host"), QStringLiteral("cat"), QStringLiteral(NETZAC_DEB_VERSION_HOST_PATH)});
}

void UpdateManager::probeFlatpakScopeAndUpdate(const QString &preferredScope, const QString &pendingDebVersion)
{
    const QString primaryScope = (preferredScope == QLatin1String("--system"))
        ? QStringLiteral("--system")
        : QStringLiteral("--user");
    const QString fallbackScope = (primaryScope == QLatin1String("--user"))
        ? QStringLiteral("--system")
        : QStringLiteral("--user");

    auto *probePrimary = new QProcess(this);
    connect(probePrimary, &QProcess::finished, this, [this, probePrimary, primaryScope, fallbackScope, pendingDebVersion](int exitCode, QProcess::ExitStatus status) {
        probePrimary->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0) {
            runFlatpakSilentUpdate(primaryScope, pendingDebVersion);
            return;
        }

        auto *probeFallback = new QProcess(this);
        connect(probeFallback, &QProcess::finished, this, [this, probeFallback, primaryScope, fallbackScope, pendingDebVersion](int fbExit, QProcess::ExitStatus fbStatus) {
            probeFallback->deleteLater();
            if (fbStatus == QProcess::NormalExit && fbExit == 0) {
                runFlatpakSilentUpdate(fallbackScope, pendingDebVersion);
                return;
            }
            appendLog(QStringLiteral("Flatpak scope probe did not find %1 in %2 or %3.")
                          .arg(QStringLiteral(NETZAC_FLATPAK_APP_ID), primaryScope, fallbackScope));
            m_checkInFlight = false;
        });
        connect(probeFallback, &QProcess::errorOccurred, this, [this, probeFallback](QProcess::ProcessError) {
            probeFallback->deleteLater();
            m_checkInFlight = false;
        });
        probeFallback->start(
            QStringLiteral("flatpak-spawn"),
            {QStringLiteral("--host"), QStringLiteral("flatpak"), QStringLiteral("info"), fallbackScope, QStringLiteral(NETZAC_FLATPAK_APP_ID)});
    });
    connect(probePrimary, &QProcess::errorOccurred, this, [this, probePrimary](QProcess::ProcessError err) {
        appendLog(QStringLiteral("flatpak-spawn scope probe error (%1).").arg(int(err)));
        probePrimary->deleteLater();
        m_checkInFlight = false;
    });
    probePrimary->start(
        QStringLiteral("flatpak-spawn"),
        {QStringLiteral("--host"), QStringLiteral("flatpak"), QStringLiteral("info"), primaryScope, QStringLiteral(NETZAC_FLATPAK_APP_ID)});
}

void UpdateManager::runFlatpakSilentUpdate(const QString &scopeFlag, const QString &pendingDebVersion)
{
    if (m_linuxProcess)
        m_linuxProcess->deleteLater();

    auto *proc = new QProcess(this);
    m_linuxProcess = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::finished, this, [this, proc, scopeFlag, pendingDebVersion](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        if (m_linuxProcess == proc)
            m_linuxProcess = nullptr;
        m_checkInFlight = false;

        appendLog(QStringLiteral("flatpak update (%1) exited with code %2 (status %3)%4")
                      .arg(scopeFlag)
                      .arg(exitCode)
                      .arg(int(status))
                      .arg(output.isEmpty() ? QString() : QStringLiteral(": ") + output));

        if (status == QProcess::NormalExit && exitCode == 0) {
            recordLastUpdateCheck(QDateTime::currentSecsSinceEpoch());
            if (!pendingDebVersion.isEmpty()) {
                QSettings settings(kSettingsOrg, kSettingsApp);
                settings.setValue(kLastDebVersionKey, pendingDebVersion);
            }
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, scopeFlag](QProcess::ProcessError err) {
        appendLog(QStringLiteral("flatpak update (%1) failed to start (error %2).")
                      .arg(scopeFlag)
                      .arg(int(err)));
        proc->deleteLater();
        if (m_linuxProcess == proc)
            m_linuxProcess = nullptr;
        m_checkInFlight = false;
    });

    appendLog(QStringLiteral("Starting silent Flatpak update (%1)...").arg(scopeFlag));
    proc->start(
        QStringLiteral("flatpak-spawn"),
        {
            QStringLiteral("--host"),
            QStringLiteral("flatpak"),
            QStringLiteral("update"),
            QStringLiteral("-y"),
            QStringLiteral("--noninteractive"),
            scopeFlag,
            QStringLiteral(NETZAC_FLATPAK_APP_ID),
        });
}

#endif
