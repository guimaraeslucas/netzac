#include "dialogs.h"
#include "hibernation.h"
#include "i18n.h"
#include "netzacwindow.h"
#include "platinum.h"
#include "preferences.h"
#include "widgets.h"

#include <QApplication>
#include <QByteArray>
#include <QByteArrayList>
#include <QCoreApplication>
#include <QCursor>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QPointer>
#include <QScreen>
#include <QStringList>
#include <QStyleHints>
#include <QTimer>
#include <QUrl>
#include <QWebEngineDownloadRequest>
#include <QWebEngineProfile>
#include <QWindow>

namespace {

bool hasCliPlatformArg(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == "-platform" || arg == "--platform" || arg.startsWith("-platform="))
            return true;
    }
    return false;
}

bool hasNvidiaProprietaryDriver()
{
#if defined(Q_OS_LINUX)
    return QFileInfo::exists(QStringLiteral("/proc/driver/nvidia/version"))
        || QFileInfo::exists(QStringLiteral("/sys/module/nvidia"));
#else
    return false;
#endif
}

void appendChromiumFlagsIfMissing(const QByteArrayList &flags)
{
    QByteArray current = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS").trimmed();
    for (const QByteArray &flag : flags) {
        if (!current.contains(flag)) {
            if (!current.isEmpty())
                current.append(' ');
            current.append(flag);
        }
    }
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", current);
}

void centerTopLevelOnScreen(QWidget &widget, QScreen *screen)
{
    if (!screen)
        return;
    if (QWindow *wh = widget.windowHandle()) {
        if (wh->screen() != screen)
            wh->setScreen(screen);
    }
    const QRect avail = screen->availableGeometry();
    QSize sz = widget.isVisible()
        ? widget.frameGeometry().size().expandedTo(widget.size())
        : widget.size();
    if (!sz.isValid() || sz.isEmpty())
        sz = widget.sizeHint();
    const QPoint topLeft(
        avail.x() + qMax(0, (avail.width() - sz.width()) / 2),
        avail.y() + qMax(0, (avail.height() - sz.height()) / 2));
    widget.move(topLeft);
}

}  // namespace

int main(int argc, char *argv[])
{
    const QString configuredLang = NetzacPreferences::configuredUiLanguage();
    initI18n(configuredLang);

    // Prevent WebEngine context-sharing and Wayland/pixman maximize/resize freezes.
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    const bool isPixman = (qEnvironmentVariable("WLR_RENDERER") == QLatin1String("pixman"));
    const bool disableGpu = NetzacPreferences::isGpuAccelerationDisabled();

    // Under Wayland with the proprietary NVIDIA driver (GL/EGL path), embedding
    // QWebEngineView promotes QMainWindow to QOpenGLCompositorBackingStore /
    // QWaylandEglWindow, which hits egl-wayland/wlroots resize stride shearing.
    // Prefer XWayland (xcb) when QT_QPA_PLATFORM permits it (e.g. "wayland;xcb")
    // so full GPU web rendering stays active without resize corruption.
    if (!isPixman && !disableGpu && !hasCliPlatformArg(argc, argv)
        && !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty()
        && !qEnvironmentVariable("DISPLAY").isEmpty()
        && hasNvidiaProprietaryDriver()) {
        const QString qpa = qEnvironmentVariable("QT_QPA_PLATFORM").trimmed().toLower();
        if (qpa.isEmpty() || qpa.contains(QLatin1String("xcb")))
            qputenv("QT_QPA_PLATFORM", "xcb");
    }

    if (isPixman || disableGpu) {
        if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
            qputenv("QT_QUICK_BACKEND", "software");
        if (disableGpu) {
            appendChromiumFlagsIfMissing({"--disable-gpu", "--disable-gpu-compositing"});
        } else if (!qEnvironmentVariableIsSet("QTWEBENGINE_CHROMIUM_FLAGS")) {
            qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-gpu --disable-gpu-compositing");
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Netzac Navigator"));
    app.setDesktopFileName(QStringLiteral("netzac"));
    installI18nTranslations(app, configuredLang);
#if defined(Q_OS_WIN)
    // Windows has no icon theme: prefer the icon embedded in the executable,
    // then the files shipped next to it.
    const QString iconDir = QCoreApplication::applicationDirPath();
    const QStringList iconCandidates = {
        QStringLiteral(":/netzac/netzac.ico"),
        iconDir + QStringLiteral("/netzac.ico"),
        iconDir + QStringLiteral("/netzac.svg"),
    };
    for (const QString &candidate : iconCandidates) {
        const QIcon icon(candidate);
        if (!icon.isNull()) {
            app.setWindowIcon(icon);
            break;
        }
    }
#endif
    QPointer<QScreen> launchScreen(QGuiApplication::screenAt(QCursor::pos()));
    if (!launchScreen)
        launchScreen = QGuiApplication::primaryScreen();

    NetzacSplashScreen splash(launchScreen.data());
    splash.show();
    app.processEvents();

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const bool systemPrefersDark =
        (app.styleHints()->colorScheme() == Qt::ColorScheme::Dark);
#else
    const bool systemPrefersDark = false;
#endif
    NetzacPreferences initialPrefs = NetzacPreferences::load();
    applyZacos9Theme(app, initialPrefs.uiTheme);

    if (!initialPrefs.uiThemePrompted) {
        splash.hide();
        app.setQuitOnLastWindowClosed(false);
        WelcomeThemeDialog welcomeDlg(initialPrefs.uiTheme, systemPrefersDark);
        welcomeDlg.adjustSize();
        centerTopLevelOnScreen(welcomeDlg, launchScreen.data());
        if (welcomeDlg.exec() == QDialog::Accepted)
            initialPrefs.uiTheme = welcomeDlg.selectedTheme();
        app.setQuitOnLastWindowClosed(true);
        initialPrefs.uiThemePrompted = true;
        initialPrefs.save();
        applyZacos9Theme(app, initialPrefs.uiTheme);
        splash.show();
        app.processEvents();
    }

    NetzacPreferences::ensureDesktopEntryRegistered();
    initialPrefs.apply(netzacProfile());
    app.processEvents();

    QObject::connect(
        netzacProfile(),
        &QWebEngineProfile::downloadRequested,
        &app,
        [](QWebEngineDownloadRequest *download) {
            if (!download)
                return;
            HibernationManager::instance()->registerDownload(download);
            auto *dlg = new DownloadDialog(download);
            dlg->show();
            dlg->raise();
            dlg->activateWindow();
        });

    QString initialUrl;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]).trimmed();
        if (arg.isEmpty() || arg.startsWith(QLatin1Char('-')))
            continue;
        const QFileInfo fi(arg);
        if (fi.exists() && fi.isFile())
            initialUrl = QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
        else
            initialUrl = arg;
        break;
    }

    NetzacWindow window(initialUrl);
    QScreen *targetScreen = launchScreen ? launchScreen.data() : QGuiApplication::primaryScreen();
    centerTopLevelOnScreen(window, targetScreen);
    window.show();
    centerTopLevelOnScreen(window, targetScreen);
    window.raise();
    window.activateWindow();
    QTimer::singleShot(0, &splash, &QWidget::close);
    return app.exec();
}
