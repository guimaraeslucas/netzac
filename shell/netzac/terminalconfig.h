#pragma once

#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QString>
#include <QStringList>

struct TerminalSettings {
    QString executable;
    QString flags;
    QString fontFamily;
    int fontSize = 13;

    static QString defaultExecutable()
    {
#if defined(Q_OS_WIN)
        return QStringLiteral("powershell.exe");
#else
        const QString envShell = qEnvironmentVariable("SHELL").trimmed();
        if (!envShell.isEmpty()) {
            const QFileInfo fi(envShell);
            if (fi.exists() && fi.isExecutable())
                return envShell;
        }
        return QStringLiteral("/bin/bash");
#endif
    }

    static QString defaultFlags()
    {
#if defined(Q_OS_WIN)
        return QString();
#else
        return QStringLiteral("-l");
#endif
    }

    static TerminalSettings defaults()
    {
        TerminalSettings cfg;
        cfg.executable.clear();
        cfg.flags = defaultFlags();
        cfg.fontFamily.clear();
        cfg.fontSize = 13;
        return cfg;
    }

    static TerminalSettings load()
    {
        QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
        TerminalSettings cfg = defaults();
        cfg.executable = s.value(QStringLiteral("terminal/executable"), cfg.executable).toString().trimmed();
        cfg.flags = s.value(QStringLiteral("terminal/flags"), cfg.flags).toString();
        cfg.fontFamily = s.value(QStringLiteral("terminal/fontFamily"), cfg.fontFamily).toString().trimmed();
        cfg.fontSize = qBound(8, s.value(QStringLiteral("terminal/fontSize"), cfg.fontSize).toInt(), 32);
        return cfg;
    }

    void save() const
    {
        QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
        s.setValue(QStringLiteral("terminal/executable"), executable.trimmed());
        s.setValue(QStringLiteral("terminal/flags"), flags);
        s.setValue(QStringLiteral("terminal/fontFamily"), fontFamily.trimmed());
        s.setValue(QStringLiteral("terminal/fontSize"), qBound(8, fontSize, 32));
    }

    QString resolvedExecutable() const
    {
        const QString trimmed = executable.trimmed();
        return trimmed.isEmpty() ? defaultExecutable() : trimmed;
    }

    QStringList parsedArgs() const
    {
        return QProcess::splitCommand(flags);
    }

    QString resolvedFontCss() const
    {
        QString fam = fontFamily.trimmed();
        if (fam.isEmpty())
            return QStringLiteral("\"JetBrains Mono\", \"IBM Plex Mono Var\", \"IBM Plex Mono\", \"Cascadia Mono\", Consolas, \"Courier New\", \"DejaVu Sans Mono\", \"Liberation Mono\", monospace");
        fam.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        fam.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        return QStringLiteral("\"%1\", \"JetBrains Mono\", Consolas, \"DejaVu Sans Mono\", \"Liberation Mono\", monospace").arg(fam);
    }

    bool shellConfigEquals(const TerminalSettings &other) const
    {
        return executable.trimmed() == other.executable.trimmed()
            && flags.trimmed() == other.flags.trimmed();
    }

    bool fontConfigEquals(const TerminalSettings &other) const
    {
        return fontFamily.trimmed() == other.fontFamily.trimmed()
            && qBound(8, fontSize, 32) == qBound(8, other.fontSize, 32);
    }
};
