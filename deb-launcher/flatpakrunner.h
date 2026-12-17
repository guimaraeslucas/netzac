#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QSocketNotifier;
class QTimer;

class FlatpakRunner : public QObject {
    Q_OBJECT

public:
    enum class InstallScope {
        None = 0,
        User,
        System,
    };

    explicit FlatpakRunner(QObject *parent = nullptr);
    ~FlatpakRunner() override;

    static bool isFlatpakAvailable();
    static InstallScope detectInstalledScope();
    static QString scopeFlag(InstallScope scope);
    static QString readHostDebVersion();
    static QString readSyncedDebVersion();
    static bool writeSyncedDebVersion(const QString &version);
    static bool hasInstallerRunBefore();
    static bool markInstallerRun();
    static bool launchFlatpakDetached(InstallScope scope, const QStringList &forwardedArgs);
    static int execFlatpakAndReplaceProcess(InstallScope scope, const QStringList &forwardedArgs);

    void startInstall(InstallScope scope);
    void startUpdate(InstallScope scope);
    void cancel();
    bool isRunning() const { return m_running; }

signals:
    void progressChanged(int percent);
    void indeterminateChanged(bool indeterminate);
    void stageChanged(const QString &stage);
    void logLineReceived(const QString &line);
    void finished(int exitCode, const QString &errorSummary);

private:
    void startPtyCommand(const QStringList &argv, const QString &initialStage);
    void processOutputChunk(const QByteArray &bytes);
    void handleOutputLine(const QString &rawLine);
    void checkChildExit();
    void cleanupPty();

    bool m_running = false;
    bool m_cancelled = false;
    bool m_sawProgress = false;
    int m_lastPercent = -1;
    QString m_lastStage;
    QString m_lastMeaningfulLine;
    QByteArray m_lineBuffer;

#if defined(Q_OS_LINUX)
    int m_masterFd = -1;
    qint64 m_childPid = -1;
    QSocketNotifier *m_readNotifier = nullptr;
    QTimer *m_waitTimer = nullptr;
#endif
};
