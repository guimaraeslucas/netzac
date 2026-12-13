#include "debianmigration.h"
#include "flatpakrunner.h"
#include "i18n.h"
#include "launcherwindow.h"
#include "netzac_version.h"
#include "zacos9theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace {

void configureLauncherTheme(QApplication &app)
{
    static constexpr const char *kFontPaths[] = {
        ":/netzac-launcher/fonts/ZacOS9System-Regular.ttf",
        ":/netzac-launcher/fonts/ZacOS9System-Italic.ttf",
        ":/netzac-launcher/fonts/ZacOS9Views-Regular.ttf",
        ":/netzac-launcher/fonts/ZacOS9Views-Italic.ttf",
    };
    for (const char *path : kFontPaths)
        QFontDatabase::addApplicationFont(QString::fromLatin1(path));

    QString zacosKey;
    for (const QString &key : QStyleFactory::keys()) {
        if (key.compare(QStringLiteral("zacos9"), Qt::CaseInsensitive) == 0) {
            zacosKey = key;
            break;
        }
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
    if (!zacosKey.isEmpty())
        app.setStyle(zacosKey);
    else
        app.setStyle(new NetzacZacos9Style());

    if (app.style()) {
        QPalette pal = app.style()->standardPalette();
        app.style()->polish(pal);
        app.setPalette(pal);
    }
}

void centerWindowOnPrimaryScreen(QWidget &w)
{
    QScreen *scr = QGuiApplication::primaryScreen();
    if (!scr)
        return;
    const QRect avail = scr->availableGeometry();
    const QSize sz = w.sizeHint().expandedTo(w.size());
    w.move(
        avail.x() + qMax(0, (avail.width() - sz.width()) / 2),
        avail.y() + qMax(0, (avail.height() - sz.height()) / 2));
}

}  // namespace

int main(int argc, char *argv[])
{
    QStringList forwardedArgs;
    forwardedArgs.reserve(qMax(0, argc - 1));
    for (int i = 1; i < argc; ++i)
        forwardedArgs.append(QString::fromLocal8Bit(argv[i]));

    const FlatpakRunner::InstallScope installedScope = FlatpakRunner::detectInstalledScope();
    const QString hostDebVersion = FlatpakRunner::readHostDebVersion();
    const QString syncedDebVersion = FlatpakRunner::readSyncedDebVersion();

    // State 3: Flatpak is installed and already synced with the current .deb version.
    if (installedScope != FlatpakRunner::InstallScope::None
        && (hostDebVersion.isEmpty() || hostDebVersion == syncedDebVersion)) {
        migrateDebianUserDataToFlatpak(false);
        return FlatpakRunner::execFlatpakAndReplaceProcess(installedScope, forwardedArgs);
    }

    QSettings settings(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    const QString uiLang = settings.value(QStringLiteral("i18n/uiLanguage")).toString().trimmed();
    initI18n(uiLang);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Netzac Navigator"));
    app.setApplicationVersion(QStringLiteral(NETZAC_VERSION));
    app.setDesktopFileName(QStringLiteral(NETZAC_FLATPAK_APP_ID));
    app.setWindowIcon(QIcon(QStringLiteral(":/netzac-launcher/netzac.svg")));
    installI18nTranslations(app, uiLang);
    configureLauncherTheme(app);

    const LauncherWindow::Mode mode =
        (installedScope == FlatpakRunner::InstallScope::None)
            ? LauncherWindow::Mode::FirstInstall
            : LauncherWindow::Mode::Updating;

    LauncherWindow win(mode, installedScope, hostDebVersion, forwardedArgs);
    centerWindowOnPrimaryScreen(win);
    win.show();
    centerWindowOnPrimaryScreen(win);
    win.raise();
    win.activateWindow();

    return app.exec();
}
