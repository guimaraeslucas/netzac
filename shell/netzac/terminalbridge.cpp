#include "terminalbridge.h"

#include "i18n.h"
#include "ptyprocess.h"

#include <QApplication>
#include <QClipboard>

TerminalBridge::TerminalBridge(const TerminalSettings &settings, QObject *parent)
    : QObject(parent)
    , m_pty(PtyProcess::create(this))
    , m_settings(settings)
    , m_utf8Decoder(QStringDecoder::Utf8)
{
    connect(m_pty, &PtyProcess::dataReceived, this, [this](const QByteArray &bytes) {
        const QString decoded = m_utf8Decoder.decode(bytes);
        if (!decoded.isEmpty())
            emit dataReceived(decoded);
    });
    connect(m_pty, &PtyProcess::finished, this, [this](int exitCode) {
        m_started = false;
        emit processExited(exitCode);
    });
}

TerminalBridge::~TerminalBridge()
{
    stopSession();
}

void TerminalBridge::applySettings(const TerminalSettings &settings, bool restartIfShellChanged)
{
    const bool shellChanged = !m_settings.shellConfigEquals(settings);
    const bool fontChanged = !m_settings.fontConfigEquals(settings);
    m_settings = settings;

    if (fontChanged)
        emit appearanceChanged(m_settings.resolvedFontCss(), qBound(8, m_settings.fontSize, 32));

    if (restartIfShellChanged && shellChanged) {
        m_utf8Decoder = QStringDecoder(QStringDecoder::Utf8);
        emit sessionRestarted();
        launchCurrentShell(m_cols, m_rows);
    }
}

void TerminalBridge::stopSession()
{
    m_started = false;
    if (m_pty)
        m_pty->terminate();
}

bool TerminalBridge::isRunning() const
{
    return m_pty && m_pty->isRunning();
}

QVariantMap TerminalBridge::initialConfig() const
{
    QVariantMap cfg;
    cfg.insert(QStringLiteral("fontFamily"), m_settings.resolvedFontCss());
    cfg.insert(QStringLiteral("fontSize"), qBound(8, m_settings.fontSize, 32));
    cfg.insert(
        QStringLiteral("exitMessage"),
        ztr("[Process exited with code %1 — press Enter to restart]"));
    return cfg;
}

void TerminalBridge::startSession(int cols, int rows)
{
    m_cols = qMax(1, cols);
    m_rows = qMax(1, rows);
    if (m_started && isRunning()) {
        m_pty->resize(m_cols, m_rows);
        return;
    }
    launchCurrentShell(m_cols, m_rows);
}

void TerminalBridge::writeInput(const QString &data)
{
    if (m_pty && !data.isEmpty())
        m_pty->write(data.toUtf8());
}

void TerminalBridge::resizePty(int cols, int rows)
{
    m_cols = qMax(1, cols);
    m_rows = qMax(1, rows);
    if (m_pty)
        m_pty->resize(m_cols, m_rows);
}

void TerminalBridge::restart(const QString &program, const QStringList &args, int cols, int rows)
{
    m_cols = qMax(1, cols);
    m_rows = qMax(1, rows);
    m_utf8Decoder = QStringDecoder(QStringDecoder::Utf8);
    if (!m_pty)
        return;
    const QString trimmedProgram = program.trimmed();
    m_started = m_pty->start(trimmedProgram, args, m_cols, m_rows);
    if (!m_started) {
        const QString exeDisplay = trimmedProgram.isEmpty()
            ? TerminalSettings::defaultExecutable()
            : trimmedProgram;
        emit dataReceived(
            QStringLiteral("\r\n\x1b[31m")
            + ztr("Failed to start shell: %1").arg(exeDisplay)
            + QStringLiteral("\x1b[0m\r\n"));
        emit processExited(127);
    }
}

void TerminalBridge::restartCurrent(int cols, int rows)
{
    m_cols = qMax(1, cols);
    m_rows = qMax(1, rows);
    m_utf8Decoder = QStringDecoder(QStringDecoder::Utf8);
    emit sessionRestarted();
    launchCurrentShell(m_cols, m_rows);
}

void TerminalBridge::copyToClipboard(const QString &text)
{
    if (QClipboard *cb = QApplication::clipboard())
        cb->setText(text);
}

QString TerminalBridge::pasteFromClipboard() const
{
    if (const QClipboard *cb = QApplication::clipboard())
        return cb->text();
    return QString();
}

bool TerminalBridge::launchCurrentShell(int cols, int rows)
{
    if (!m_pty)
        return false;
    const QString configuredExe = m_settings.executable.trimmed();
    const QStringList args = m_settings.parsedArgs();
    m_started = m_pty->start(configuredExe, args, qMax(1, cols), qMax(1, rows));
    if (!m_started) {
        emit dataReceived(
            QStringLiteral("\r\n\x1b[31m")
            + ztr("Failed to start shell: %1").arg(m_settings.resolvedExecutable())
            + QStringLiteral("\x1b[0m\r\n"));
        emit processExited(127);
    }
    return m_started;
}
