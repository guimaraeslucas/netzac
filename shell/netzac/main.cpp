#include "debianmigration.h"
#include "dialogs.h"
#include "hibernation.h"
#include "i18n.h"
#include "netzac_version.h"
#include "netzacwindow.h"
#include "platinum.h"
#include "preferences.h"
#include "updater.h"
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
#include <QWebEngineUrlScheme>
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

void appendDisabledChromiumFeatures(const QByteArrayList &features)
{
    QList<QByteArray> tokens;
    const QByteArray current = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS").trimmed();
    if (!current.isEmpty()) {
        for (const QByteArray &part : current.split(' ')) {
            if (!part.isEmpty())
                tokens.append(part);
        }
    }

    static const QByteArray prefix("--disable-features=");
    int disableIdx = -1;
    for (int i = 0; i < tokens.size(); ++i) {
        if (tokens.at(i).startsWith(prefix)) {
            disableIdx = i;
            break;
        }
    }

    QByteArrayList merged;
    if (disableIdx >= 0) {
        const QByteArray existing = tokens.at(disableIdx).mid(prefix.size());
        for (const QByteArray &f : existing.split(',')) {
            const QByteArray clean = f.trimmed();
            if (!clean.isEmpty() && !merged.contains(clean))
                merged.append(clean);
        }
    }
    for (const QByteArray &f : features) {
        const QByteArray clean = f.trimmed();
        if (!clean.isEmpty() && !merged.contains(clean))
            merged.append(clean);
    }

    const QByteArray newToken = prefix + merged.join(',');
    if (disableIdx >= 0)
        tokens[disableIdx] = newToken;
    else
        tokens.append(newToken);

    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", tokens.join(' '));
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
    setPlatinumWindowPosition(&widget, topLeft);
}

}  // namespace

int main(int argc, char *argv[])
{
#if defined(Q_OS_LINUX)
    if (QFileInfo::exists(QStringLiteral("/.flatpak-info")))
        migrateDebianUserDataToFlatpak(true);
#endif
    const QString configuredLang = NetzacPreferences::configuredUiLanguage();
    initI18n(configuredLang);

    // Prevent WebEngine context-sharing and Wayland/pixman maximize/resize freezes.
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    QWebEngineUrlScheme assetScheme(QByteArrayLiteral("netzac-asset"));
    assetScheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    assetScheme.setFlags(
        QWebEngineUrlScheme::SecureScheme
        | QWebEngineUrlScheme::CorsEnabled
        | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        | QWebEngineUrlScheme::FetchApiAllowed
#endif
    );
    QWebEngineUrlScheme::registerScheme(assetScheme);

    const bool isPixman = (qEnvironmentVariable("WLR_RENDERER") == QLatin1String("pixman"));
    const bool disableGpu = NetzacPreferences::isGpuAccelerationDisabled();

    // Under Wayland (Mesa or proprietary NVIDIA on wlroots), embedding
    // QWebEngineView promotes QMainWindow from QWaylandShmBackingStore to
    // QOpenGLCompositorBackingStore / QWaylandEglWindow (rhiFlush). On wlroots,
    // that hybrid GL/SHM path causes the raster QWidget chrome around
    // QWebEngineView to turn black whenever Chromium submits new frames (e.g.
    // animated SVG/CSS or mouse movement in the viewport) until a window resize
    // reallocates the backing store, and on NVIDIA it also triggers resize
    // stride shearing. Prefer XWayland (xcb) whenever an X11 DISPLAY is active
    // and QT_QPA_PLATFORM permits xcb (e.g. unset or "wayland;xcb") so full GPU
    // web rendering stays active without Wayland backing-store corruption.
    // Passing "-platform wayland" or setting "QT_QPA_PLATFORM=wayland" still
    // preserves native Wayland.
    if (!isPixman && !disableGpu && !hasCliPlatformArg(argc, argv)
        && !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty()
        && !qEnvironmentVariable("DISPLAY").isEmpty()) {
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

    // QtWebEngine lacks Chrome's autofill/ambient passkey UI, so disable WebAuthn
    // auto-prompt mediation features while keeping modal WebAuthn (hardware keys /
    // biometrics) enabled.
    appendDisabledChromiumFeatures({
        "WebAuthenticationImmediateGet",
        "WebAuthenticationImmediateGetAutoselect",
        "WebAuthenticationAmbient",
        "WebAuthenticationAmbientSignin",
        "WebAuthenticationConditionalCreate",
    });

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Netzac Navigator"));
    app.setApplicationVersion(QStringLiteral(NETZAC_VERSION));
    // Flatpak exports the desktop file and icon under the application ID.
    const QString desktopFileName = qEnvironmentVariableIsEmpty("FLATPAK_ID")
        ? QStringLiteral("netzac")
        : qEnvironmentVariable("FLATPAK_ID");
    app.setDesktopFileName(desktopFileName);
    installI18nTranslations(app, configuredLang);
    NetzacPreferences::applyPendingProfileCleanup();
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

    NetzacPreferences initialPrefs = NetzacPreferences::load();
    setUiFontMode(initialPrefs.uiFontMode);

    NetzacSplashScreen splash(launchScreen.data());
    splash.showSplash();
    app.processEvents();

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const bool systemPrefersDark =
        (app.styleHints()->colorScheme() == Qt::ColorScheme::Dark);
#else
    const bool systemPrefersDark = false;
#endif
    applyZacos9Theme(app, initialPrefs.uiTheme);

    if (!initialPrefs.uiThemePrompted) {
        splash.hideSplash();
        app.setQuitOnLastWindowClosed(false);
        WelcomeThemeDialog welcomeDlg(initialPrefs.uiTheme, systemPrefersDark);
        welcomeDlg.adjustSize();
        centerTopLevelOnScreen(welcomeDlg, launchScreen.data());
        QTimer::singleShot(0, &welcomeDlg, [&welcomeDlg, launchScreen]() {
            centerTopLevelOnScreen(welcomeDlg, launchScreen.data());
        });
        if (welcomeDlg.exec() == QDialog::Accepted)
            initialPrefs.uiTheme = welcomeDlg.selectedTheme();
        app.setQuitOnLastWindowClosed(true);
        initialPrefs.uiThemePrompted = true;
        initialPrefs.save();
        applyZacos9Theme(app, initialPrefs.uiTheme);
        splash.showSplash();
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

    if (initialUrl.isEmpty() && !initialPrefs.welcomeShown) {
        initialPrefs.welcomeShown = true;
        initialPrefs.save();
        initialUrl = QStringLiteral("about:welcome");
    }

    NetzacWindow window(initialUrl);
    QScreen *targetScreen = launchScreen ? launchScreen.data() : QGuiApplication::primaryScreen();
    centerTopLevelOnScreen(window, targetScreen);
    window.show();
    centerTopLevelOnScreen(window, targetScreen);
    window.raise();
    window.activateWindow();
    QTimer::singleShot(0, &splash, &NetzacSplashScreen::closeSplash);

#if defined(Q_OS_WIN)
    QObject::connect(
        UpdateManager::instance(),
        &UpdateManager::updateAvailable,
        &window,
        [&window](const UpdateInfo &info) {
            QWidget *parentWin = QApplication::activeWindow();
            if (!parentWin)
                parentWin = &window;
            UpdateAvailableDialog prompt(info, parentWin);
            if (prompt.exec() == QDialog::Accepted) {
                auto *dlDlg = new UpdateDownloadDialog(UpdateManager::instance(), info, parentWin);
                dlDlg->open();
            }
        });
#endif
    UpdateManager::instance()->start();

    return app.exec();
}
