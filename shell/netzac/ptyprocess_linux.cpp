#include "ptyprocess.h"

#if defined(Q_OS_LINUX)
#include "terminalconfig.h"

#include <QDir>
#include <QFile>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <cerrno>
#include <cstdlib>
#include <pty.h>
#include <signal.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace {

bool runningInsideFlatpak()
{
    return QFile::exists(QStringLiteral("/.flatpak-info"))
        || !qEnvironmentVariableIsEmpty("FLATPAK_ID");
}

QString flatpakSpawnExecutable()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("flatpak-spawn"));
    if (!found.isEmpty())
        return found;
    const QString fallback = QStringLiteral("/usr/bin/flatpak-spawn");
    return QFile::exists(fallback) ? fallback : QString();
}

QString shellQuote(const QString &value)
{
    QString quoted = value;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

}  // namespace

class PtyProcessLinux final : public PtyProcess {
public:
    explicit PtyProcessLinux(QObject *parent = nullptr) : PtyProcess(parent) {}
    ~PtyProcessLinux() override { terminate(); }

    bool start(const QString &program, const QStringList &args, int cols, int rows) override
    {
        terminate();

        const bool flatpak = runningInsideFlatpak();

        QString exe;
        if (!program.trimmed().isEmpty())
            exe = program.trimmed();
        else if (!flatpak)
            exe = TerminalSettings::defaultExecutable();

        QStringList commandArgs = args;
        bool rawTransport = false;

        // Inside Flatpak the sandbox has its own shell and home. Ask the host
        // through flatpak-spawn so the terminal uses the real host shell,
        // user keys and filesystem instead of the sandboxed runtime.
        if (flatpak) {
            const QString spawn = flatpakSpawnExecutable();
            if (!spawn.isEmpty()) {
                QString hostCommand;
                if (exe.isEmpty()) {
                    // Flatpak resets SHELL to /bin/sh inside the sandbox and
                    // the host session-helper may not carry the user's shell.
                    hostCommand = QStringLiteral(
                        "sh_bin=\"${SHELL:-}\"; "
                        "if [ -z \"$sh_bin\" ] || [ \"$sh_bin\" = \"/bin/sh\" ] || [ ! -x \"$sh_bin\" ]; then "
                        "pw_sh=\"$(getent passwd \"$(id -un)\" 2>/dev/null | cut -d: -f7)\"; "
                        "case \"$pw_sh\" in \"\"|*/nologin|*/false) ;; *) if [ -x \"$pw_sh\" ]; then sh_bin=\"$pw_sh\"; fi ;; esac; "
                        "fi; "
                        "if [ -z \"$sh_bin\" ] || [ \"$sh_bin\" = \"/bin/sh\" ] || [ ! -x \"$sh_bin\" ]; then "
                        "if [ -x /bin/bash ]; then sh_bin=/bin/bash; "
                        "elif [ -x /usr/bin/bash ]; then sh_bin=/usr/bin/bash; "
                        "else sh_bin=/bin/sh; fi; "
                        "fi; "
                        "export SHELL=\"$sh_bin\"; "
                        "exec \"$sh_bin\"");
                } else {
                    hostCommand = QStringLiteral("exec ") + shellQuote(exe);
                }
                for (const QString &a : args) {
                    if (!a.isEmpty())
                        hostCommand += QLatin1Char(' ') + shellQuote(a);
                }

                // The pty created inside the sandbox cannot become the
                // controlling terminal of the host session. Allocate a real
                // host pty with script(1) so the shell gets a prompt, colors
                // and job control. stty sane undoes the raw mode copied from
                // the sandbox-side transport pty.
                QStringList hostArgs;
                hostArgs << QStringLiteral("--host")
                         << QStringLiteral("--env=TERM=xterm-256color")
                         << QStringLiteral("--env=COLORTERM=truecolor")
                         << QStringLiteral("--watch-bus")
                         << QStringLiteral("--")
                         << QStringLiteral("/usr/bin/script")
                         << QStringLiteral("-q")
                         << QStringLiteral("-e")
                         << QStringLiteral("-c")
                         << QStringLiteral("stty sane; ") + hostCommand
                         << QStringLiteral("/dev/null");
                commandArgs = hostArgs;
                exe = spawn;
                rawTransport = true;
            } else {
                exe = TerminalSettings::defaultExecutable();
            }
        }

        const QByteArray exeBytes = QFile::encodeName(exe);

        std::vector<std::string> argStorage;
        argStorage.reserve(static_cast<size_t>(commandArgs.size()) + 1);
        argStorage.emplace_back(exeBytes.constData(), static_cast<size_t>(exeBytes.size()));
        for (const QString &a : commandArgs) {
            if (!a.isEmpty()) {
                const QByteArray ba = a.toLocal8Bit();
                argStorage.emplace_back(ba.constData(), static_cast<size_t>(ba.size()));
            }
        }
        std::vector<char *> argv;
        argv.reserve(argStorage.size() + 1);
        for (std::string &s : argStorage)
            argv.push_back(s.data());
        argv.push_back(nullptr);

        const QString homeDir = QDir::homePath();
        const QByteArray homeBytes = homeDir.isEmpty() ? QByteArray() : QFile::encodeName(homeDir);

        winsize ws{};
        ws.ws_col = static_cast<unsigned short>(qMax(1, cols));
        ws.ws_row = static_cast<unsigned short>(qMax(1, rows));

        childPid_ = ::forkpty(&masterFd_, nullptr, nullptr, &ws);
        if (childPid_ < 0) {
            masterFd_ = -1;
            return false;
        }

        if (childPid_ == 0) {
            if (rawTransport) {
                // The sandbox-side pty is only a transport to the host pty.
                // Keep it raw so Ctrl+C, arrows and Tab reach the host shell.
                struct termios term {};
                if (::tcgetattr(STDIN_FILENO, &term) == 0) {
                    ::cfmakeraw(&term);
                    ::tcsetattr(STDIN_FILENO, TCSANOW, &term);
                }
            }
            ::setenv("TERM", "xterm-256color", 1);
            ::setenv("COLORTERM", "truecolor", 1);
            if (!homeBytes.isEmpty()) {
                if (::chdir(homeBytes.constData()) != 0) {
                    // Ignore chdir failure and stay in inherited cwd.
                }
            }
            ::execvp(exeBytes.constData(), argv.data());
            ::_exit(127);
        }

        readNotifier_ = new QSocketNotifier(masterFd_, QSocketNotifier::Read, this);
        connect(readNotifier_, &QSocketNotifier::activated, this, [this]() {
            if (masterFd_ < 0)
                return;
            char buf[4096];
            const ssize_t n = ::read(masterFd_, buf, sizeof(buf));
            if (n > 0) {
                emit dataReceived(QByteArray(buf, static_cast<int>(n)));
                return;
            }
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                return;

            cleanupIo();
            int status = 0;
            int code = 0;
            if (childPid_ > 0) {
                pid_t r = -1;
                do {
                    r = ::waitpid(childPid_, &status, 0);
                } while (r < 0 && errno == EINTR);
                if (r > 0 && WIFEXITED(status))
                    code = WEXITSTATUS(status);
                else if (r > 0 && WIFSIGNALED(status))
                    code = 128 + WTERMSIG(status);
                childPid_ = -1;
            }
            emit finished(code);
        });
        return true;
    }

    void write(const QByteArray &data) override
    {
        if (masterFd_ < 0 || data.isEmpty())
            return;
        const char *p = data.constData();
        qsizetype rem = data.size();
        while (rem > 0) {
            const ssize_t w = ::write(masterFd_, p, static_cast<size_t>(rem));
            if (w > 0) {
                p += w;
                rem -= w;
            } else if (w < 0 && errno == EINTR) {
                continue;
            } else {
                break;
            }
        }
    }

    void resize(int cols, int rows) override
    {
        if (masterFd_ < 0)
            return;
        winsize ws{};
        ws.ws_col = static_cast<unsigned short>(qMax(1, cols));
        ws.ws_row = static_cast<unsigned short>(qMax(1, rows));
        ::ioctl(masterFd_, TIOCSWINSZ, &ws);
    }

    void terminate() override
    {
        cleanupIo();
        if (childPid_ > 0) {
            ::kill(-childPid_, SIGHUP);
            ::kill(childPid_, SIGHUP);
            int status = 0;
            if (::waitpid(childPid_, &status, WNOHANG) == 0) {
                usleep(20000);
                if (::waitpid(childPid_, &status, WNOHANG) == 0) {
                    ::kill(childPid_, SIGKILL);
                    ::waitpid(childPid_, &status, 0);
                }
            }
            childPid_ = -1;
        }
    }

    bool isRunning() const override
    {
        return masterFd_ >= 0 && childPid_ > 0;
    }

private:
    void cleanupIo()
    {
        if (readNotifier_) {
            readNotifier_->setEnabled(false);
            delete readNotifier_;
            readNotifier_ = nullptr;
        }
        if (masterFd_ >= 0) {
            ::close(masterFd_);
            masterFd_ = -1;
        }
    }

    int masterFd_ = -1;
    pid_t childPid_ = -1;
    QSocketNotifier *readNotifier_ = nullptr;
};

PtyProcess *PtyProcess::create(QObject *parent)
{
    return new PtyProcessLinux(parent);
}
#endif
