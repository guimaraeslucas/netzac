#include "flatpakrunner.h"

#include "i18n.h"
#include "netzac_version.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>

#if defined(Q_OS_LINUX)
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>
#endif

namespace {

constexpr const char *kSetupSystemHelper = "/usr/libexec/netzac-flatpak-setup-system";

QString bootstrapperConfPath()
{
    QString configRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (configRoot.isEmpty())
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    return configRoot + QStringLiteral("/NetZac/deb-bootstrapper.conf");
}

QString stripAnsiSequences(const QString &input)
{
    static const QRegularExpression kAnsiRx(
        QStringLiteral("\\x1B(?:\\[[0-9;?]*[ -/]*[@-~]|\\][^\\x07\\x1B]*(?:\\x07|\\x1B\\\\)|[@-Z\\\\-_])"));
    QString out = input;
    out.remove(kAnsiRx);
    return out;
}

bool probeScopeInstalled(const QString &scopeFlag)
{
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(
        QStringLiteral("flatpak"),
        {QStringLiteral("info"), scopeFlag, QStringLiteral(NETZAC_FLATPAK_APP_ID)});
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

}  // namespace

FlatpakRunner::FlatpakRunner(QObject *parent)
    : QObject(parent)
{
}

FlatpakRunner::~FlatpakRunner()
{
    cancel();
    cleanupPty();
}

bool FlatpakRunner::isFlatpakAvailable()
{
    return !QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty();
}

FlatpakRunner::InstallScope FlatpakRunner::detectInstalledScope()
{
    if (!isFlatpakAvailable())
        return InstallScope::None;
    if (probeScopeInstalled(QStringLiteral("--user")))
        return InstallScope::User;
    if (probeScopeInstalled(QStringLiteral("--system")))
        return InstallScope::System;
    return InstallScope::None;
}

QString FlatpakRunner::scopeFlag(InstallScope scope)
{
    return scope == InstallScope::System
        ? QStringLiteral("--system")
        : QStringLiteral("--user");
}

QString FlatpakRunner::readHostDebVersion()
{
    QFile file(QStringLiteral(NETZAC_DEB_VERSION_HOST_PATH));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(file.readAll()).trimmed();
}

QString FlatpakRunner::readSyncedDebVersion()
{
    const QString path = bootstrapperConfPath();
    if (!QFileInfo::exists(path))
        return QString();
    QSettings settings(path, QSettings::IniFormat);
    return settings.value(QStringLiteral("synced_deb_version")).toString().trimmed();
}

bool FlatpakRunner::writeSyncedDebVersion(const QString &version)
{
    if (version.trimmed().isEmpty())
        return false;
    const QString path = bootstrapperConfPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(QStringLiteral("synced_deb_version"), version.trimmed());
    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool FlatpakRunner::hasInstallerRunBefore()
{
    const QString path = bootstrapperConfPath();
    if (!QFileInfo::exists(path))
        return false;
    QSettings settings(path, QSettings::IniFormat);
    return settings.value(QStringLiteral("installer_ran"), false).toBool()
        || settings.value(QStringLiteral("debian_migration_done"), false).toBool()
        || !settings.value(QStringLiteral("synced_deb_version")).toString().trimmed().isEmpty();
}

bool FlatpakRunner::markInstallerRun()
{
    const QString path = bootstrapperConfPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(QStringLiteral("installer_ran"), true);
    settings.setValue(QStringLiteral("debian_migration_done"), true);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool FlatpakRunner::launchFlatpakDetached(InstallScope scope, const QStringList &forwardedArgs)
{
    QStringList args;
    args << QStringLiteral("run");
    if (scope == InstallScope::System)
        args << QStringLiteral("--system");
    else if (scope == InstallScope::User)
        args << QStringLiteral("--user");
    args << QStringLiteral(NETZAC_FLATPAK_APP_ID);
    args << forwardedArgs;
    return QProcess::startDetached(QStringLiteral("flatpak"), args);
}

int FlatpakRunner::execFlatpakAndReplaceProcess(InstallScope scope, const QStringList &forwardedArgs)
{
#if defined(Q_OS_LINUX)
    std::vector<QByteArray> storage;
    storage.reserve(size_t(forwardedArgs.size()) + 4);
    storage.push_back(QByteArrayLiteral("flatpak"));
    storage.push_back(QByteArrayLiteral("run"));
    if (scope == InstallScope::System)
        storage.push_back(QByteArrayLiteral("--system"));
    else if (scope == InstallScope::User)
        storage.push_back(QByteArrayLiteral("--user"));
    storage.push_back(QByteArrayLiteral(NETZAC_FLATPAK_APP_ID));
    for (const QString &arg : forwardedArgs)
        storage.push_back(arg.toLocal8Bit());

    std::vector<char *> argv;
    argv.reserve(storage.size() + 1);
    for (QByteArray &item : storage)
        argv.push_back(item.data());
    argv.push_back(nullptr);

    ::execvp("flatpak", argv.data());
    return 127;
#else
    return launchFlatpakDetached(scope, forwardedArgs) ? 0 : 127;
#endif
}

void FlatpakRunner::startInstall(InstallScope scope)
{
    if (m_running)
        return;

    if (!isFlatpakAvailable()) {
        emit finished(
            127,
            ztr("Flatpak is not installed on this system. Please install the 'flatpak' package and try again."));
        return;
    }

    if (scope == InstallScope::System) {
        if (QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()) {
            emit finished(
                127,
                ztr("PolicyKit (pkexec) was not found. Choose Local User installation or install policykit-1."));
            return;
        }
        startPtyCommand(
            {
                QStringLiteral("pkexec"),
                QString::fromLatin1(kSetupSystemHelper),
                QStringLiteral("install"),
            },
            ztr("Requesting administrator permission..."));
        return;
    }

    const QString userShellScript = QStringLiteral(
        "set -eu\n"
        "printf '[NETZAC_STAGE] Adding Flathub runtime repository...\\n'\n"
        "flatpak remote-add --user --if-not-exists flathub '%1'\n"
        "printf '[NETZAC_STAGE] Adding official Netzac Flatpak repository...\\n'\n"
        "flatpak remote-add --user --if-not-exists '%2' '%3'\n"
        "printf '[NETZAC_STAGE] Downloading and installing Netzac Navigator...\\n'\n"
        "exec flatpak install --user -y --noninteractive '%2' '%4'\n")
        .arg(
            QStringLiteral(NETZAC_FLATHUB_REPO_URL),
            QStringLiteral(NETZAC_FLATPAK_REPO_NAME),
            QStringLiteral(NETZAC_FLATPAK_REPO_URL),
            QStringLiteral(NETZAC_FLATPAK_APP_ID));

    startPtyCommand(
        {QStringLiteral("/bin/sh"), QStringLiteral("-c"), userShellScript},
        ztr("Preparing Flatpak repositories..."));
}

void FlatpakRunner::startUpdate(InstallScope scope)
{
    if (m_running)
        return;

    if (!isFlatpakAvailable()) {
        emit finished(
            127,
            ztr("Flatpak is not installed on this system. Please install the 'flatpak' package and try again."));
        return;
    }

    if (scope == InstallScope::System) {
        if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()
            && QFileInfo::exists(QString::fromLatin1(kSetupSystemHelper))) {
            startPtyCommand(
                {
                    QStringLiteral("pkexec"),
                    QString::fromLatin1(kSetupSystemHelper),
                    QStringLiteral("update"),
                },
                ztr("Updating Netzac Navigator..."));
            return;
        }
    }

    startPtyCommand(
        {
            QStringLiteral("flatpak"),
            QStringLiteral("update"),
            QStringLiteral("-y"),
            QStringLiteral("--noninteractive"),
            scopeFlag(scope),
            QStringLiteral(NETZAC_FLATPAK_APP_ID),
        },
        ztr("Updating Netzac Navigator..."));
}

void FlatpakRunner::startPtyCommand(const QStringList &argv, const QString &initialStage)
{
    m_running = true;
    m_cancelled = false;
    m_sawProgress = false;
    m_lastPercent = -1;
    m_lastStage = initialStage;
    m_lastMeaningfulLine.clear();
    m_lineBuffer.clear();

    emit indeterminateChanged(true);
    emit stageChanged(initialStage);

#if defined(Q_OS_LINUX)
    struct winsize ws{};
    ws.ws_col = 120;
    ws.ws_row = 30;

    int masterFd = -1;
    int slaveFd = -1;
    if (::openpty(&masterFd, &slaveFd, nullptr, nullptr, &ws) != 0) {
        m_running = false;
        emit finished(1, ztr("Failed to allocate a pseudo-terminal: %1")
                             .arg(QString::fromLocal8Bit(std::strerror(errno))));
        return;
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        const int err = errno;
        ::close(masterFd);
        ::close(slaveFd);
        m_running = false;
        emit finished(1, ztr("Failed to start installer process: %1")
                             .arg(QString::fromLocal8Bit(std::strerror(err))));
        return;
    }

    if (pid == 0) {
        ::close(masterFd);
        ::setsid();
        ::ioctl(slaveFd, TIOCSCTTY, 0);
        ::dup2(slaveFd, STDIN_FILENO);
        ::dup2(slaveFd, STDOUT_FILENO);
        ::dup2(slaveFd, STDERR_FILENO);
        if (slaveFd > STDERR_FILENO)
            ::close(slaveFd);

        ::setenv("LC_ALL", "C", 1);
        ::setenv("TERM", "xterm-256color", 1);

        std::vector<QByteArray> storage;
        storage.reserve(size_t(argv.size()));
        for (const QString &arg : argv)
            storage.push_back(arg.toLocal8Bit());
        std::vector<char *> cArgv;
        cArgv.reserve(storage.size() + 1);
        for (QByteArray &item : storage)
            cArgv.push_back(item.data());
        cArgv.push_back(nullptr);

        ::execvp(cArgv[0], cArgv.data());
        _exit(127);
    }

    ::close(slaveFd);
    const int flags = ::fcntl(masterFd, F_GETFL, 0);
    if (flags >= 0)
        ::fcntl(masterFd, F_SETFL, flags | O_NONBLOCK);

    m_masterFd = masterFd;
    m_childPid = qint64(pid);

    m_readNotifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Read, this);
    connect(m_readNotifier, &QSocketNotifier::activated, this, [this]() {
        char buf[4096];
        while (m_masterFd >= 0) {
            const ssize_t n = ::read(m_masterFd, buf, sizeof(buf));
            if (n > 0) {
                processOutputChunk(QByteArray(buf, int(n)));
            } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                break;
            } else {
                if (m_readNotifier)
                    m_readNotifier->setEnabled(false);
                break;
            }
        }
    });

    m_waitTimer = new QTimer(this);
    m_waitTimer->setInterval(120);
    connect(m_waitTimer, &QTimer::timeout, this, &FlatpakRunner::checkChildExit);
    m_waitTimer->start();
#else
    Q_UNUSED(argv);
    m_running = false;
    emit finished(1, ztr("The Debian Flatpak bootstrapper requires Linux."));
#endif
}

void FlatpakRunner::processOutputChunk(const QByteArray &bytes)
{
    m_lineBuffer.append(bytes);
    int splitIdx = -1;
    for (int i = 0; i < m_lineBuffer.size(); ++i) {
        const char ch = m_lineBuffer.at(i);
        if (ch == '\n' || ch == '\r') {
            if (i > splitIdx + 1) {
                const QByteArray slice = m_lineBuffer.mid(splitIdx + 1, i - (splitIdx + 1));
                handleOutputLine(QString::fromUtf8(slice));
            }
            splitIdx = i;
        }
    }
    if (splitIdx >= 0)
        m_lineBuffer.remove(0, splitIdx + 1);
}

void FlatpakRunner::handleOutputLine(const QString &rawLine)
{
    const QString clean = stripAnsiSequences(rawLine).trimmed();
    if (clean.isEmpty())
        return;

    if (clean.startsWith(QLatin1String("[NETZAC_STAGE] "))) {
        const QString stage = clean.mid(15).trimmed();
        if (!stage.isEmpty()) {
            m_lastStage = stage;
            emit stageChanged(stage);
            emit logLineReceived(stage);
        }
        return;
    }

    m_lastMeaningfulLine = clean;
    emit logLineReceived(clean);

    // Update human-readable stage from Flatpak output lines.
    if (clean.contains(QLatin1String("org.kde.Platform"))
        || clean.contains(QLatin1String("io.qt.qtwebengine"))
        || clean.contains(QLatin1String("org.freedesktop."))) {
        const QString runtimeStage = ztr("Downloading and installing Qt 6 WebEngine runtime...");
        if (m_lastStage != runtimeStage) {
            m_lastStage = runtimeStage;
            emit stageChanged(runtimeStage);
        }
    } else if (clean.contains(QLatin1String(NETZAC_FLATPAK_APP_ID))
               || clean.contains(QLatin1String("Installing br.com.g3pix.netzac"))
               || clean.contains(QLatin1String("Updating br.com.g3pix.netzac"))) {
        const QString appStage = ztr("Downloading and installing Netzac Navigator...");
        if (m_lastStage != appStage) {
            m_lastStage = appStage;
            emit stageChanged(appStage);
        }
    }

    static const QRegularExpression kPercentRx(QStringLiteral("\\b(\\d{1,3})%"));
    const QRegularExpressionMatch match = kPercentRx.match(clean);
    if (match.hasMatch()) {
        bool ok = false;
        const int pct = match.captured(1).toInt(&ok);
        if (ok && pct >= 0 && pct <= 100) {
            if (!m_sawProgress) {
                m_sawProgress = true;
                emit indeterminateChanged(false);
            }
            if (pct != m_lastPercent) {
                m_lastPercent = pct;
                emit progressChanged(pct);
            }
        }
    }
}

void FlatpakRunner::checkChildExit()
{
#if defined(Q_OS_LINUX)
    if (m_childPid <= 0)
        return;

    // Drain any buffered bytes from the PTY master fd before checking waitpid.
    if (m_masterFd >= 0) {
        char buf[4096];
        while (true) {
            const ssize_t n = ::read(m_masterFd, buf, sizeof(buf));
            if (n > 0)
                processOutputChunk(QByteArray(buf, int(n)));
            else
                break;
        }
    }

    int status = 0;
    const pid_t res = ::waitpid(pid_t(m_childPid), &status, WNOHANG);
    if (res <= 0)
        return;

    if (!m_lineBuffer.isEmpty()) {
        handleOutputLine(QString::fromUtf8(m_lineBuffer));
        m_lineBuffer.clear();
    }

    int exitCode = 1;
    if (WIFEXITED(status))
        exitCode = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        exitCode = 128 + WTERMSIG(status);

    m_childPid = -1;
    m_running = false;
    cleanupPty();

    if (m_cancelled) {
        emit finished(130, ztr("Installation was cancelled."));
        return;
    }

    if (exitCode == 0) {
        emit indeterminateChanged(false);
        emit progressChanged(100);
        emit finished(0, QString());
        return;
    }

    QString summary;
    if (exitCode == 126 || exitCode == 127) {
        summary = ztr("Administrator authorization was cancelled or could not be completed (exit code %1).").arg(exitCode);
    } else if (!m_lastMeaningfulLine.isEmpty()) {
        summary = ztr("Flatpak exited with code %1: %2").arg(exitCode).arg(m_lastMeaningfulLine);
    } else {
        summary = ztr("Flatpak exited with code %1. Check your network connection and try again.").arg(exitCode);
    }
    emit finished(exitCode, summary);
#endif
}

void FlatpakRunner::cancel()
{
    m_cancelled = true;
#if defined(Q_OS_LINUX)
    if (m_childPid > 0) {
        ::kill(-pid_t(m_childPid), SIGTERM);
        ::kill(pid_t(m_childPid), SIGTERM);
    }
#endif
}

void FlatpakRunner::cleanupPty()
{
#if defined(Q_OS_LINUX)
    if (m_waitTimer) {
        m_waitTimer->stop();
        m_waitTimer->deleteLater();
        m_waitTimer = nullptr;
    }
    if (m_readNotifier) {
        m_readNotifier->setEnabled(false);
        m_readNotifier->deleteLater();
        m_readNotifier = nullptr;
    }
    if (m_masterFd >= 0) {
        ::close(m_masterFd);
        m_masterFd = -1;
    }
#endif
}
