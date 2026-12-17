#include "debianmigration.h"
#include "flatpakrunner.h"
#include "i18n.h"
#include "launcherwindow.h"
#include "netzac_version.h"
#include "zacos9theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QIcon>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QVariant>

namespace {

QVariant readNetzacSetting(const QString &key)
{
    const QString home = QDir::homePath();
    QStringList candidates;
    if (!home.isEmpty()) {
        candidates << (home + QStringLiteral("/.var/app/") + QStringLiteral(NETZAC_FLATPAK_APP_ID)
                       + QStringLiteral("/config/zacos9/netzac.conf"));
    }
    QString cfgRoot = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgRoot.isEmpty() && !home.isEmpty())
        cfgRoot = home + QStringLiteral("/.config");
    if (!cfgRoot.isEmpty())
        candidates << (cfgRoot + QStringLiteral("/zacos9/netzac.conf"));

    for (const QString &path : candidates) {
        if (!QFileInfo::exists(path))
            continue;
        const QSettings settings(path, QSettings::IniFormat);
        if (settings.contains(key))
            return settings.value(key);
    }
    return {};
}

QPalette makeLauncherPlatinumLightPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(QStringLiteral("#dddddd")));
    pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#000000")));
    pal.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f0f0f0")));
    pal.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffdc")));
    pal.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#000000")));
    pal.setColor(QPalette::Text, QColor(QStringLiteral("#000000")));
    pal.setColor(QPalette::Button, QColor(QStringLiteral("#cccccc")));
    pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#000000")));
    pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Light, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#e6e6e6")));
    pal.setColor(QPalette::Mid, QColor(QStringLiteral("#aaaaaa")));
    pal.setColor(QPalette::Dark, QColor(QStringLiteral("#888888")));
    pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#000000")));
    pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#6666cc")));
    pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Link, QColor(QStringLiteral("#0000ee")));
    pal.setColor(QPalette::LinkVisited, QColor(QStringLiteral("#551a8b")));
    const QColor disabledText(QStringLiteral("#777777"));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    return pal;
}

QPalette makeLauncherPlatinumDarkPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(QStringLiteral("#2b2b2b")));
    pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#eeeeee")));
    pal.setColor(QPalette::Base, QColor(QStringLiteral("#1e1e1e")));
    pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#262626")));
    pal.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#333333")));
    pal.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#eeeeee")));
    pal.setColor(QPalette::Text, QColor(QStringLiteral("#eeeeee")));
    pal.setColor(QPalette::Button, QColor(QStringLiteral("#363636")));
    pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#eeeeee")));
    pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Light, QColor(QStringLiteral("#4c4c4c")));
    pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#3e3e3e")));
    pal.setColor(QPalette::Mid, QColor(QStringLiteral("#262626")));
    pal.setColor(QPalette::Dark, QColor(QStringLiteral("#181818")));
    pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#0c0c0c")));
    pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#6666cc")));
    pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Link, QColor(QStringLiteral("#88aaff")));
    pal.setColor(QPalette::LinkVisited, QColor(QStringLiteral("#bb99ff")));
    const QColor disabledText(QStringLiteral("#808080"));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    return pal;
}

void configureLauncherTheme(QApplication &app, int configuredTheme)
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

    int effectiveTheme = configuredTheme;
    if (effectiveTheme < 0 || effectiveTheme > 3)
        effectiveTheme = 0;
    if (zacosKey.isEmpty() && effectiveTheme == 0)
        effectiveTheme = 3;

    switch (effectiveTheme) {
    case 0:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->unsetColorScheme();
#endif
        if (!zacosKey.isEmpty())
            app.setStyle(zacosKey);
        if (app.style()) {
            QPalette pal = app.style()->standardPalette();
            app.style()->polish(pal);
            app.setPalette(pal);
        }
        break;
    case 1:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
        app.setStyle(QStringLiteral("Fusion"));
        app.setPalette(makeLauncherPlatinumLightPalette());
        break;
    case 2:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#endif
        app.setStyle(QStringLiteral("Fusion"));
        app.setPalette(makeLauncherPlatinumDarkPalette());
        break;
    case 3:
    default:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
        app.setStyle(new NetzacZacos9Style());
        if (app.style()) {
            QPalette pal = app.style()->standardPalette();
            app.style()->polish(pal);
            app.setPalette(pal);
        } else {
            app.setPalette(makeLauncherPlatinumLightPalette());
        }
        break;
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
    const bool installerAlreadyRan = FlatpakRunner::hasInstallerRunBefore();

    // State 3: Flatpak is installed and already synced with the current .deb version.
    if (installedScope != FlatpakRunner::InstallScope::None
        && (hostDebVersion.isEmpty() || hostDebVersion == syncedDebVersion)) {
        if (!installerAlreadyRan) {
            migrateDebianUserDataToFlatpak(false);
            FlatpakRunner::markInstallerRun();
        }
        return FlatpakRunner::execFlatpakAndReplaceProcess(installedScope, forwardedArgs);
    }

    const QString uiLang = readNetzacSetting(QStringLiteral("i18n/uiLanguage")).toString().trimmed();
    initI18n(uiLang);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Netzac Navigator"));
    app.setApplicationVersion(QStringLiteral(NETZAC_VERSION));
    app.setDesktopFileName(QStringLiteral(NETZAC_FLATPAK_APP_ID));
    app.setWindowIcon(QIcon(QStringLiteral(":/netzac-launcher/netzac.svg")));
    installI18nTranslations(app, uiLang);

    const QVariant themeVar = readNetzacSetting(QStringLiteral("appearance/uiTheme"));
    bool okTheme = false;
    const int uiTheme = themeVar.isValid() ? themeVar.toInt(&okTheme) : 0;
    configureLauncherTheme(app, okTheme ? uiTheme : 0);

    const LauncherWindow::Mode mode =
        (installedScope == FlatpakRunner::InstallScope::None)
            ? LauncherWindow::Mode::FirstInstall
            : LauncherWindow::Mode::Updating;

    LauncherWindow win(mode, installedScope, hostDebVersion, forwardedArgs, !installerAlreadyRan);
    centerWindowOnPrimaryScreen(win);
    win.show();
    centerWindowOnPrimaryScreen(win);
    win.raise();
    win.activateWindow();

    return app.exec();
}
