#include "ptyprocess.h"

#if defined(Q_OS_WIN)
#include <QDir>
#include <QFileInfo>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

class PtyProcessWin final : public PtyProcess {
public:
    explicit PtyProcessWin(QObject *parent = nullptr) : PtyProcess(parent) {}
    ~PtyProcessWin() override { terminate(); }

    bool start(const QString &program, const QStringList &args, int cols, int rows) override
    {
        terminate();

        HANDLE hPtyInRead = INVALID_HANDLE_VALUE;
        HANDLE hPtyOutWrite = INVALID_HANDLE_VALUE;
        if (!CreatePipe(&hPtyInRead, &hPipeOutWrite_, nullptr, 0))
            return false;
        if (!CreatePipe(&hPipeInRead_, &hPtyOutWrite, nullptr, 0)) {
            CloseHandle(hPtyInRead);
            CloseHandle(hPipeOutWrite_);
            hPipeOutWrite_ = INVALID_HANDLE_VALUE;
            return false;
        }

        COORD size{};
        size.X = static_cast<SHORT>(qMax(1, cols));
        size.Y = static_cast<SHORT>(qMax(1, rows));

        if (FAILED(CreatePseudoConsole(size, hPtyInRead, hPtyOutWrite, 0, &hPC_))) {
            CloseHandle(hPtyInRead);
            CloseHandle(hPtyOutWrite);
            terminate();
            return false;
        }

        CloseHandle(hPtyInRead);
        CloseHandle(hPtyOutWrite);

        const QString exe = program.trimmed().isEmpty()
            ? QStringLiteral("powershell.exe")
            : program.trimmed();
        const QString cmdLine = buildCommandLine(exe, args);
        std::wstring wCmd = cmdLine.toStdWString();
        std::vector<wchar_t> cmdBuf(wCmd.begin(), wCmd.end());
        cmdBuf.push_back(L'\0');

        std::wstring wCwd;
        const QString homePath = QDir::toNativeSeparators(QDir::homePath());
        if (!homePath.isEmpty() && QFileInfo::exists(homePath))
            wCwd = homePath.toStdWString();

        STARTUPINFOEXW siex{};
        siex.StartupInfo.cb = sizeof(STARTUPINFOEXW);
        SIZE_T attrSize = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
        siex.lpAttributeList = static_cast<PPROC_THREAD_ATTRIBUTE_LIST>(
            HeapAlloc(GetProcessHeap(), 0, attrSize));
        if (!siex.lpAttributeList
            || !InitializeProcThreadAttributeList(siex.lpAttributeList, 1, 0, &attrSize)
            || !UpdateProcThreadAttribute(
                siex.lpAttributeList,
                0,
                PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                hPC_,
                sizeof(HPCON),
                nullptr,
                nullptr)) {
            if (siex.lpAttributeList)
                HeapFree(GetProcessHeap(), 0, siex.lpAttributeList);
            terminate();
            return false;
        }

        PROCESS_INFORMATION pi{};
        const BOOL ok = CreateProcessW(
            nullptr,
            cmdBuf.data(),
            nullptr,
            nullptr,
            FALSE,
            EXTENDED_STARTUPINFO_PRESENT,
            nullptr,
            wCwd.empty() ? nullptr : wCwd.c_str(),
            &siex.StartupInfo,
            &pi);

        DeleteProcThreadAttributeList(siex.lpAttributeList);
        HeapFree(GetProcessHeap(), 0, siex.lpAttributeList);

        if (!ok) {
            terminate();
            return false;
        }

        hProcess_ = pi.hProcess;
        CloseHandle(pi.hThread);

        running_.store(true);
        readerThread_ = std::thread([this]() {
            char buf[4096];
            DWORD readBytes = 0;
            while (running_.load()
                && ReadFile(hPipeInRead_, buf, sizeof(buf), &readBytes, nullptr)
                && readBytes > 0) {
                QByteArray chunk(buf, static_cast<int>(readBytes));
                QMetaObject::invokeMethod(this, [this, chunk]() {
                    if (running_.load())
                        emit dataReceived(chunk);
                }, Qt::QueuedConnection);
            }
            const bool naturalExit = running_.exchange(false);
            DWORD exitCode = 0;
            if (naturalExit && hProcess_ != INVALID_HANDLE_VALUE) {
                WaitForSingleObject(hProcess_, 500);
                GetExitCodeProcess(hProcess_, &exitCode);
                QMetaObject::invokeMethod(this, [this, exitCode]() {
                    emit finished(static_cast<int>(exitCode));
                }, Qt::QueuedConnection);
            }
        });

        return true;
    }

    void write(const QByteArray &data) override
    {
        if (hPipeOutWrite_ == INVALID_HANDLE_VALUE || data.isEmpty())
            return;
        const char *p = data.constData();
        DWORD remaining = static_cast<DWORD>(data.size());
        while (remaining > 0) {
            DWORD written = 0;
            if (!WriteFile(hPipeOutWrite_, p, remaining, &written, nullptr) || written == 0)
                break;
            p += written;
            remaining -= written;
        }
    }

    void resize(int cols, int rows) override
    {
        if (!hPC_)
            return;
        COORD size{};
        size.X = static_cast<SHORT>(qMax(1, cols));
        size.Y = static_cast<SHORT>(qMax(1, rows));
        ResizePseudoConsole(hPC_, size);
    }

    void terminate() override
    {
        running_.store(false);
        if (hPC_) {
            ClosePseudoConsole(hPC_);
            hPC_ = nullptr;
        }
        if (hProcess_ != INVALID_HANDLE_VALUE) {
            TerminateProcess(hProcess_, 0);
        }
        if (readerThread_.joinable())
            readerThread_.join();
        if (hPipeInRead_ != INVALID_HANDLE_VALUE) {
            CloseHandle(hPipeInRead_);
            hPipeInRead_ = INVALID_HANDLE_VALUE;
        }
        if (hPipeOutWrite_ != INVALID_HANDLE_VALUE) {
            CloseHandle(hPipeOutWrite_);
            hPipeOutWrite_ = INVALID_HANDLE_VALUE;
        }
        if (hProcess_ != INVALID_HANDLE_VALUE) {
            CloseHandle(hProcess_);
            hProcess_ = INVALID_HANDLE_VALUE;
        }
    }

    bool isRunning() const override
    {
        return running_.load();
    }

private:
    static QString quoteWinArg(const QString &arg)
    {
        if (!arg.isEmpty()
            && !arg.contains(QLatin1Char(' '))
            && !arg.contains(QLatin1Char('\t'))
            && !arg.contains(QLatin1Char('"'))) {
            return arg;
        }
        QString out;
        out.reserve(arg.size() + 4);
        out.append(QLatin1Char('"'));
        int backslashes = 0;
        for (const QChar ch : arg) {
            if (ch == QLatin1Char('\\')) {
                ++backslashes;
            } else if (ch == QLatin1Char('"')) {
                out.append(QString(backslashes * 2 + 1, QLatin1Char('\\')));
                out.append(QLatin1Char('"'));
                backslashes = 0;
            } else {
                if (backslashes > 0) {
                    out.append(QString(backslashes, QLatin1Char('\\')));
                    backslashes = 0;
                }
                out.append(ch);
            }
        }
        if (backslashes > 0)
            out.append(QString(backslashes * 2, QLatin1Char('\\')));
        out.append(QLatin1Char('"'));
        return out;
    }

    static QString buildCommandLine(const QString &exe, const QStringList &args)
    {
        QStringList parts;
        parts << quoteWinArg(exe);
        for (const QString &a : args) {
            if (!a.isEmpty())
                parts << quoteWinArg(a);
        }
        return parts.join(QLatin1Char(' '));
    }

    HPCON hPC_ = nullptr;
    HANDLE hPipeInRead_ = INVALID_HANDLE_VALUE;
    HANDLE hPipeOutWrite_ = INVALID_HANDLE_VALUE;
    HANDLE hProcess_ = INVALID_HANDLE_VALUE;
    std::thread readerThread_;
    std::atomic<bool> running_{false};
};

PtyProcess *PtyProcess::create(QObject *parent)
{
    return new PtyProcessWin(parent);
}
#endif
