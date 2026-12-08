#pragma once

#include "terminalconfig.h"

#include <QObject>
#include <QString>
#include <QStringDecoder>
#include <QStringList>
#include <QVariantMap>

class PtyProcess;

class TerminalBridge : public QObject {
    Q_OBJECT

public:
    explicit TerminalBridge(const TerminalSettings &settings, QObject *parent = nullptr);
    ~TerminalBridge() override;

    void applySettings(const TerminalSettings &settings, bool restartIfShellChanged);
    void stopSession();
    bool isRunning() const;

public slots:
    QVariantMap initialConfig() const;
    void startSession(int cols, int rows);
    void writeInput(const QString &data);
    void resizePty(int cols, int rows);
    void restart(const QString &program, const QStringList &args, int cols, int rows);
    void restartCurrent(int cols, int rows);
    void copyToClipboard(const QString &text);
    QString pasteFromClipboard() const;

signals:
    void dataReceived(const QString &utf8Chunk);
    void processExited(int exitCode);
    void appearanceChanged(const QString &fontFamily, int fontSize);
    void sessionRestarted();

private:
    bool launchCurrentShell(int cols, int rows);

    PtyProcess *m_pty = nullptr;
    TerminalSettings m_settings;
    QStringDecoder m_utf8Decoder;
    int m_cols = 80;
    int m_rows = 24;
    bool m_started = false;
};
