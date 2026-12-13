#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

struct UpdateInfo {
    QString versionDisplay;
    QString rawVersion;
    QString installerName;
    QUrl installerUrl;
    qint64 installerSize = 0;
    QUrl checksumUrl;
    QString releaseNotes;
};

class UpdateManager : public QObject {
    Q_OBJECT

public:
    static constexpr qint64 kCheckIntervalSeconds = 86400;

    static UpdateManager *instance();

    void start();
    void checkNow(bool interactive = false);
    void startDownload(const UpdateInfo &info);
    void cancelDownload();

    static bool launchWindowsInstallerAndQuit(const QString &installerPath, QString *errorOut = nullptr);

signals:
    void updateAvailable(const UpdateInfo &info);
    void noUpdateAvailable(bool interactive);
    void checkFailed(const QString &error, bool interactive);
    void downloadProgress(qint64 received, qint64 total);
    void downloadStatusChanged(const QString &status);
    void downloadFinished(const QString &localFilePath);
    void downloadFailed(const QString &error);

private:
    explicit UpdateManager(QObject *parent = nullptr);

    void performStartupCheck();
    void checkIfDue(bool interactive);
    void runPlatformUpdateCheck(bool interactive, const QString &forcedDebVersion);
    void appendLog(const QString &line) const;

#if defined(Q_OS_WIN)
    void checkWindowsRelease(bool interactive);
    void verifyDownloadedInstaller(const QString &finalPath);
    void finishDownloadFailure(const QString &error);
#elif defined(Q_OS_LINUX)
    static bool isRunningInFlatpak();
    static QString preferredFlatpakScopeFromInfo();
    static QString readHostDebVersionDirect();
    void probeHostDebVersionAndCheck(bool interactive);
    void probeFlatpakScopeAndUpdate(const QString &preferredScope, const QString &pendingDebVersion);
    void runFlatpakSilentUpdate(const QString &scopeFlag, const QString &pendingDebVersion);
#endif

    QTimer m_startupTimer;
    QTimer m_dailyTimer;
    QNetworkAccessManager *m_nam = nullptr;
    bool m_checkInFlight = false;
    bool m_downloadInFlight = false;

    QPointer<QNetworkReply> m_downloadReply;
    QPointer<QNetworkReply> m_checksumReply;
    QFile *m_partFile = nullptr;
    QString m_partPath;
    QString m_targetPath;
    UpdateInfo m_activeDownloadInfo;

#if defined(Q_OS_LINUX)
    QPointer<QProcess> m_linuxProcess;
#endif
};
