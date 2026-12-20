#include "preferences.h"

#include "adblocker.h"
#include "bookmarks.h"
#include "history.h"
#include "i18n.h"
#include "netzac_version.h"
#include "platinum.h"
#include "webview.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QLocale>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QWebEngineCookieStore>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlSchemeHandler>
#include <QtWebEngineCore/qtwebenginecoreglobal.h>

#include <initializer_list>
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QWebEngineClientHints>
#include <QWebEnginePermission>
#endif

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincred.h>
#endif

namespace {

class NetzacAssetSchemeHandler : public QWebEngineUrlSchemeHandler {
public:
    using QWebEngineUrlSchemeHandler::QWebEngineUrlSchemeHandler;

    void requestStarted(QWebEngineUrlRequestJob *job) override
    {
        if (!job)
            return;
        const QUrl url = job->requestUrl();
        if (url.host() != QLatin1String("global")) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }
        QString name = url.path();
        while (name.startsWith(QLatin1Char('/')))
            name.remove(0, 1);
        if (name.isEmpty() || name.contains(QLatin1Char('/'))
            || name.contains(QLatin1Char('\\')) || name.contains(QStringLiteral(".."))) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }

        auto *file = new QFile(QStringLiteral(":/netzac/html/global/") + name, job);
        if (!file->open(QIODevice::ReadOnly)) {
            delete file;
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }

        QByteArray mimeType = QByteArrayLiteral("application/octet-stream");
        const QString lower = name.toLower();
        if (lower.endsWith(QLatin1String(".woff2")))
            mimeType = QByteArrayLiteral("font/woff2");
        else if (lower.endsWith(QLatin1String(".ttf")))
            mimeType = QByteArrayLiteral("font/ttf");
        else if (lower.endsWith(QLatin1String(".css")))
            mimeType = QByteArrayLiteral("text/css; charset=utf-8");
        else if (lower.endsWith(QLatin1String(".ico")))
            mimeType = QByteArrayLiteral("image/x-icon");
        else if (lower.endsWith(QLatin1String(".svg")))
            mimeType = QByteArrayLiteral("image/svg+xml");

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        job->setAdditionalResponseHeaders({
            {QByteArrayLiteral("Access-Control-Allow-Origin"), QByteArrayLiteral("*")},
            {QByteArrayLiteral("Cache-Control"), QByteArrayLiteral("public, max-age=31536000")},
        });
#endif
        job->reply(mimeType, file);
    }
};

QString realChromiumFullVersion()
{
    const char *raw = qWebEngineChromiumVersion();
    if (raw && *raw) {
        const QString s = QString::fromLatin1(raw).trimmed();
        static const QRegularExpression kVerRe(QStringLiteral("^(\\d+(?:\\.\\d+){0,3})"));
        const QRegularExpressionMatch m = kVerRe.match(s);
        if (m.hasMatch())
            return m.captured(1);
    }
    return QStringLiteral("134.0.0.0");
}

QString realChromiumMajorVersion()
{
    const QString full = realChromiumFullVersion();
    const QString major = full.section(QLatin1Char('.'), 0, 0);
    bool ok = false;
    if (major.toInt(&ok) >= 90 && ok)
        return major;
    return QStringLiteral("134");
}

const QByteArray &chromeLinuxUaBytes()
{
    static const QByteArray ua = QStringLiteral(
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%1.0.0.0 Safari/537.36")
        .arg(realChromiumMajorVersion())
        .toLatin1();
    return ua;
}

const QByteArray &chromeWindowsUaBytes()
{
    static const QByteArray ua = QStringLiteral(
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%1.0.0.0 Safari/537.36")
        .arg(realChromiumMajorVersion())
        .toLatin1();
    return ua;
}

constexpr const char *kFirefoxLinuxUa =
    "Mozilla/5.0 (X11; Linux x86_64; rv:136.0) Gecko/20100101 Firefox/136.0";
constexpr const char *kSafariMacUa =
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 Safari/605.1.15";
constexpr const char *kNetzacMacUa =
    "Mozilla/4.08 (Macintosh; U; PPC) NetZacNavigator/1.0";

bool isLegacyBuiltinUa(const QString &ua, QString *detectedPreset)
{
    const QString trimmed = ua.trimmed();
    if (trimmed.isEmpty())
        return false;

    const bool hasLegacyTag = trimmed.endsWith(QLatin1String(" NetZac/1.0"))
        && (trimmed.contains(QLatin1String("Chrome/"))
            || trimmed.contains(QLatin1String("Firefox/"))
            || trimmed.contains(QLatin1String("Safari/")));
    const bool hasLegacyHardcodedVer = trimmed.contains(QLatin1String("Chrome/155.0.0.0"))
        || trimmed.contains(QLatin1String("Firefox/158.0"))
        || trimmed.contains(QLatin1String("Version/27.0 Safari/605.1.15"));

    if (!hasLegacyTag && !hasLegacyHardcodedVer)
        return false;

    if (detectedPreset) {
        if (trimmed.contains(QLatin1String("Firefox/")))
            *detectedPreset = QStringLiteral("firefox_linux");
        else if (trimmed.contains(QLatin1String("Macintosh")) && !trimmed.contains(QLatin1String("Chrome/")))
            *detectedPreset = QStringLiteral("safari_macos");
        else if (trimmed.contains(QLatin1String("Windows NT")))
            *detectedPreset = QStringLiteral("chrome_windows");
        else
            *detectedPreset = QStringLiteral("chrome_linux");
    }
    return true;
}

void applyBrowserIdentity(
    QWebEngineProfile *profile,
    const QString &ua,
    const QString &acceptLangHeader)
{
    if (!profile)
        return;

    profile->setHttpUserAgent(ua);
    profile->setHttpAcceptLanguage(acceptLangHeader);

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QWebEngineClientHints *ch = profile->clientHints();
    if (!ch)
        return;

    const bool isChromiumUa = ua.contains(QLatin1String("Chrome/"))
        && !ua.contains(QLatin1String("Firefox/"))
        && !ua.contains(QLatin1String("NetZacNavigator/"));
    if (!isChromiumUa) {
        ch->setAllClientHintsEnabled(false);
        return;
    }

    // Use Chromium's genuine UserAgentMetadata ("Chromium" + GREASE brand)
    // instead of falsely claiming "Google Chrome" in Sec-CH-UA.
    ch->resetAll();
    ch->setAllClientHintsEnabled(true);

    static const QRegularExpression kChromeMajorRe(QStringLiteral("Chrome/(\\d+)"));
    const QRegularExpressionMatch match = kChromeMajorRe.match(ua);
    const QString uaMajor = match.hasMatch() ? match.captured(1) : realChromiumMajorVersion();
    if (uaMajor != realChromiumMajorVersion())
        ch->setFullVersion(QStringLiteral("%1.0.0.0").arg(uaMajor));

    if (ua.contains(QLatin1String("Mobile")))
        ch->setIsMobile(true);

    if (ua.contains(QLatin1String("Windows"))) {
#if !defined(Q_OS_WIN)
        ch->setPlatform(QStringLiteral("Windows"));
        ch->setPlatformVersion(QStringLiteral("10.0.0"));
#endif
    } else if (ua.contains(QLatin1String("Macintosh")) || ua.contains(QLatin1String("Mac OS X"))) {
#if !defined(Q_OS_MACOS)
        ch->setPlatform(QStringLiteral("macOS"));
        ch->setPlatformVersion(QStringLiteral("14.0.0"));
#endif
    } else {
#if !defined(Q_OS_LINUX)
        ch->setPlatform(QStringLiteral("Linux"));
        ch->setPlatformVersion(QStringLiteral("6.6.0"));
#endif
    }
#endif
}

QString googleLoginCompatUserAgentFor(const QString &configuredUa)
{
    const bool isChromiumUa = configuredUa.contains(QLatin1String("Chrome/"))
        && !configuredUa.contains(QLatin1String("Firefox/"))
        && !configuredUa.contains(QLatin1String("NetZacNavigator/"));
    if (!isChromiumUa)
        return QString();

    if (configuredUa.contains(QLatin1String("Windows")))
        return QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:140.0) Gecko/20100101 Firefox/140.0");
    if (configuredUa.contains(QLatin1String("Macintosh")) || configuredUa.contains(QLatin1String("Mac OS X")))
        return QStringLiteral("Mozilla/5.0 (Macintosh; Intel Mac OS X 10.15; rv:140.0) Gecko/20100101 Firefox/140.0");
    return QStringLiteral("Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0");
}

QString normalizeBcp47Tag(const QString &raw)
{
    QString clean = raw.section(QLatin1Char(';'), 0, 0).trimmed();
    clean.replace(QLatin1Char('_'), QLatin1Char('-'));
    if (clean.isEmpty()
        || clean.compare(QLatin1String("C"), Qt::CaseInsensitive) == 0
        || clean.compare(QLatin1String("POSIX"), Qt::CaseInsensitive) == 0) {
        return QString();
    }

    QStringList parts = clean.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return QString();

    parts[0] = parts[0].toLower();
    if (parts.size() == 3 && parts[1].compare(QLatin1String("latn"), Qt::CaseInsensitive) == 0)
        parts.removeAt(1);

    for (int i = 1; i < parts.size(); ++i) {
        QString &p = parts[i];
        if (p.size() == 4) {
            p = p.toLower();
            p[0] = p[0].toUpper();
        } else if (p.size() == 2) {
            p = p.toUpper();
        } else {
            p = p.toLower();
        }
    }
    return parts.join(QLatin1Char('-'));
}

bool isEnglishTag(const QString &tag)
{
    return tag.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0
        || tag.startsWith(QLatin1String("en-"), Qt::CaseInsensitive);
}

QString defaultRegionForShortUiLang(const QString &uiLang)
{
    const QString norm = normalizeBcp47Tag(uiLang);
    if (norm.isEmpty())
        return QString();
    if (norm.contains(QLatin1Char('-')))
        return norm;

    const QLocale sys = QLocale::system();
    QStringList sysCandidates = {sys.name()};
    sysCandidates.append(sys.uiLanguages());
    for (const QString &rawSys : sysCandidates) {
        const QString normSys = normalizeBcp47Tag(rawSys);
        if (normSys.startsWith(norm + QLatin1Char('-'), Qt::CaseInsensitive))
            return normSys;
    }

    struct MapEntry {
        const char *lang;
        const char *regional;
    };
    static const MapEntry kRegionMap[] = {
        {"pt", "pt-BR"},
        {"en", "en-US"},
        {"es", "es-ES"},
        {"fr", "fr-FR"},
        {"de", "de-DE"},
        {"it", "it-IT"},
        {"ja", "ja-JP"},
        {"zh", "zh-CN"},
        {"ru", "ru-RU"},
        {"ar", "ar-SA"},
        {"ko", "ko-KR"},
        {"nl", "nl-NL"},
    };
    for (const auto &m : kRegionMap) {
        if (norm.compare(QLatin1String(m.lang), Qt::CaseInsensitive) == 0)
            return QString::fromLatin1(m.regional);
    }
    return norm;
}

void appendUniqueTag(QStringList &out, const QString &tag)
{
    if (!tag.isEmpty() && !out.contains(tag, Qt::CaseInsensitive))
        out.append(tag);
}

}  // namespace

QString NetzacPreferences::defaultUserAgentPresetId()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("chrome_windows");
#else
    return QStringLiteral("chrome_linux");
#endif
}

QString NetzacPreferences::defaultChromeUserAgent()
{
#if defined(Q_OS_WIN)
    return QString::fromLatin1(chromeWindowsUaBytes());
#else
    return QString::fromLatin1(chromeLinuxUaBytes());
#endif
}

QVector<NetzacPreferences::PresetEntry> NetzacPreferences::searchEnginePresets()
{
    return {
        {"duckduckgo", ztr("DuckDuckGo"), "https://duckduckgo.com/?q=%1"},
        {"google", ztr("Google"), "https://www.google.com/search?q=%1"},
        {"wiby", ztr("Wiby (Old Web)"), "https://wiby.me/?q=%1"},
        {"wikipedia", ztr("Wikipedia"), "https://en.wikipedia.org/w/index.php?search=%1"},
        {"bing", ztr("Bing"), "https://www.bing.com/search?q=%1"},
    };
}

QVector<NetzacPreferences::PresetEntry> NetzacPreferences::userAgentPresets()
{
#if defined(Q_OS_WIN)
    return {
        {"chrome_windows", ztr("Chrome (Windows) — Default"), chromeWindowsUaBytes().constData()},
        {"chrome_linux", ztr("Chrome (Linux)"), chromeLinuxUaBytes().constData()},
        {"firefox_linux", ztr("Firefox (Linux)"), kFirefoxLinuxUa},
        {"safari_macos", ztr("Safari (macOS)"), kSafariMacUa},
        {"netzac_mac", ztr("Netzac Navigator"), kNetzacMacUa},
        {"custom", ztr("Custom"), ""},
    };
#else
    return {
        {"chrome_linux", ztr("Chrome (Linux) — Default"), chromeLinuxUaBytes().constData()},
        {"chrome_windows", ztr("Chrome (Windows)"), chromeWindowsUaBytes().constData()},
        {"firefox_linux", ztr("Firefox (Linux)"), kFirefoxLinuxUa},
        {"safari_macos", ztr("Safari (macOS)"), kSafariMacUa},
        {"netzac_mac", ztr("Netzac Navigator"), kNetzacMacUa},
        {"custom", ztr("Custom"), ""},
    };
#endif
}

QVector<NetzacPreferences::PresetEntry> NetzacPreferences::uiLanguagePresets()
{
    return {
        {"", ztr("System Default"), ""},
        {"en", QStringLiteral("English"), "en"},
        {"pt", QStringLiteral("Português (Brasil)"), "pt"},
        {"es", QStringLiteral("Español"), "es"},
        {"fr_FR", QStringLiteral("Français (France)"), "fr_FR"},
        {"fr_CA", QStringLiteral("Français (Canada)"), "fr_CA"},
        {"de", QStringLiteral("Deutsch"), "de"},
        {"it", QStringLiteral("Italiano"), "it"},
        {"ja", QStringLiteral("日本語"), "ja"},
        {"zh_CN", QStringLiteral("简体中文"), "zh_CN"},
        {"ru", QStringLiteral("Русский"), "ru"},
        {"ar", QStringLiteral("العربية"), "ar"},
    };
}

QVector<NetzacPreferences::PresetEntry> NetzacPreferences::webLanguageChoices()
{
    return {
        {"pt-BR", ztr("Portuguese (Brazil) [pt-BR]"), "pt-BR"},
        {"pt", ztr("Portuguese [pt]"), "pt"},
        {"en-US", ztr("English (United States) [en-US]"), "en-US"},
        {"en-GB", ztr("English (United Kingdom) [en-GB]"), "en-GB"},
        {"en", ztr("English [en]"), "en"},
        {"es-ES", ztr("Spanish (Spain) [es-ES]"), "es-ES"},
        {"es-419", ztr("Spanish (Latin America) [es-419]"), "es-419"},
        {"es", ztr("Spanish [es]"), "es"},
        {"fr-FR", ztr("French (France) [fr-FR]"), "fr-FR"},
        {"fr-CA", ztr("French (Canada) [fr-CA]"), "fr-CA"},
        {"fr", ztr("French [fr]"), "fr"},
        {"de-DE", ztr("German (Germany) [de-DE]"), "de-DE"},
        {"de", ztr("German [de]"), "de"},
        {"it-IT", ztr("Italian (Italy) [it-IT]"), "it-IT"},
        {"it", ztr("Italian [it]"), "it"},
        {"ja", ztr("Japanese [ja]"), "ja"},
        {"zh-CN", ztr("Chinese (Simplified) [zh-CN]"), "zh-CN"},
        {"zh-TW", ztr("Chinese (Traditional) [zh-TW]"), "zh-TW"},
        {"ru", ztr("Russian [ru]"), "ru"},
        {"ar", ztr("Arabic [ar]"), "ar"},
        {"ko", ztr("Korean [ko]"), "ko"},
        {"nl", ztr("Dutch [nl]"), "nl"},
    };
}

QStringList NetzacPreferences::effectiveAcceptLanguages(
    const QStringList &languages,
    const QString &uiLanguage)
{
    QStringList userList;
    for (const QString &raw : languages)
        appendUniqueTag(userList, normalizeBcp47Tag(raw));

    // Preserve explicit 3+ language lists that already end with an English fallback.
    if (userList.size() >= 3 && isEnglishTag(userList.last()))
        return userList;

    QStringList seed = userList;
    if (seed.isEmpty()) {
        const QString uiSeed = defaultRegionForShortUiLang(uiLanguage);
        if (!uiSeed.isEmpty())
            appendUniqueTag(seed, uiSeed);

        const QLocale sys = QLocale::system();
        const QString sysName = normalizeBcp47Tag(sys.name());
        if (uiSeed.isEmpty() || !isEnglishTag(sysName))
            appendUniqueTag(seed, sysName);
        for (const QString &rawSys : sys.uiLanguages()) {
            const QString normSys = normalizeBcp47Tag(rawSys);
            if (seed.isEmpty() || (!isEnglishTag(normSys) && seed.size() < 2))
                appendUniqueTag(seed, normSys);
        }
    }

    QStringList result;
    bool hadBareEnglish = false;
    for (const QString &tag : seed) {
        if (tag.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0) {
            hadBareEnglish = true;
            continue;
        }
        appendUniqueTag(result, tag);
        const int dash = tag.indexOf(QLatin1Char('-'));
        if (dash > 0) {
            const QString base = tag.left(dash);
            if (!isEnglishTag(base))
                appendUniqueTag(result, base);
        }
    }

    // Ensure English fallback at the end (keeping at least one en-* and final English entry).
    bool hasEnglishRegional = false;
    for (const QString &tag : result) {
        if (tag.startsWith(QLatin1String("en-"), Qt::CaseInsensitive)) {
            hasEnglishRegional = true;
            break;
        }
    }
    if (!hasEnglishRegional && !hadBareEnglish)
        appendUniqueTag(result, QStringLiteral("en-US"));

    if (hadBareEnglish || !result.contains(QLatin1String("en"), Qt::CaseInsensitive))
        appendUniqueTag(result, QStringLiteral("en"));

    if (result.isEmpty() || !isEnglishTag(result.last())) {
        if (!result.contains(QLatin1String("en-US"), Qt::CaseInsensitive))
            result.append(QStringLiteral("en-US"));
        else if (!result.contains(QLatin1String("en-GB"), Qt::CaseInsensitive))
            result.append(QStringLiteral("en-GB"));
        else
            result.append(QStringLiteral("en-CA"));
    }

    static const char *kEnglishFillers[] = {"en-US", "en-GB", "en-CA"};
    for (const char *filler : kEnglishFillers) {
        if (result.size() >= 3)
            break;
        const QString tag = QString::fromLatin1(filler);
        if (!result.contains(tag, Qt::CaseInsensitive))
            result.insert(result.size() - 1, tag);
    }

    return result;
}

QString NetzacPreferences::formatAcceptLanguageHeader(
    const QStringList &languages,
    const QString &uiLanguage)
{
    const QStringList cleaned = effectiveAcceptLanguages(languages, uiLanguage);
    QStringList parts;
    parts.reserve(cleaned.size());
    for (int i = 0; i < cleaned.size(); ++i) {
        if (i == 0) {
            parts.append(cleaned.at(i));
        } else {
            const double q = qMax(0.1, 1.0 - (0.1 * i));
            parts.append(QStringLiteral("%1;q=%2").arg(cleaned.at(i), QString::number(q, 'f', 1)));
        }
    }
    // No space after commas: QtWebEngine splits on ',' without trimming when building navigator.languages.
    return parts.join(QLatin1Char(','));
}

QString NetzacPreferences::configuredUiLanguage()
{
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    return s.value(QStringLiteral("i18n/uiLanguage"), QString()).toString().trimmed();
}

QVector<NetzacPreferences::AccentEntry> NetzacPreferences::scrollbarAccentPresets()
{
    return {
        {"system", ztr("System (ZacOS 9)"), ""},
        {"lavender", ztr("Lavender"), "#9999ff"},
        {"graphite", ztr("Graphite"), "#cccccc"},
        {"gold", ztr("Gold"), "#ffe699"},
        {"bronze", ztr("Bronze"), "#e8c7b0"},
        {"ivy", ztr("Ivy"), "#33cc66"},
        {"ocean", ztr("Ocean"), "#9edbfa"},
        {"rose", ztr("Rose"), "#f2a6bf"},
        {"plum", ztr("Plum"), "#e0adeb"},
    };
}

QStringList NetzacPreferences::defaultAdBlockSubscriptions()
{
    return {
        QStringLiteral("https://easylist.to/easylist/easylist.txt"),
        QStringLiteral("https://easylist.to/easylist/easyprivacy.txt"),
        QStringLiteral("https://malware-filter.gitlab.io/malware-filter/urlhaus-filter-domains.txt"),
    };
}

QString NetzacPreferences::userAgentForPreset(const QString &presetId)
{
    for (const auto &entry : userAgentPresets()) {
        if (presetId == QLatin1String(entry.id))
            return QString::fromLatin1(entry.value);
    }
    return QString();
}

QVector<NetzacPreferences::PersonalToolbarItem> NetzacPreferences::defaultPersonalToolbar()
{
    return {
        {ztr("Home"), QStringLiteral("about:netzac"), QStringLiteral("home"), false, {}},
        {ztr("Google"), QStringLiteral("https://google.com"), QStringLiteral("search"), false, {}},
        {ztr("ZacOS 9"), QStringLiteral("https://github.com/chromasystemprofessional/Zac-OS-9"), QStringLiteral("guide"), false, {}},
        {ztr("Macintosh Repository"), QStringLiteral("https://www.macintoshrepository.org/"), QStringLiteral("page"), false, {}},
        {ztr("E-Maculation"), QStringLiteral("https://www.emaculation.com/forum/"), QStringLiteral("page"), false, {}},
        {ztr("Internet"), QString(), QStringLiteral("folder"), true, {
            {ztr("Macintosh Repository"), QStringLiteral("https://www.macintoshrepository.org/")},
            {ztr("NPR Text"), QStringLiteral("https://text.npr.org")},
            {ztr("CNN Lite"), QStringLiteral("https://lite.cnn.com")},
            {ztr("Wikipedia"), QStringLiteral("https://en.wikipedia.org")},
            {ztr("Internet Archive"), QStringLiteral("https://web.archive.org")},
        }},
    };
}

QVector<NetzacPreferences::SitesSidebarItem> NetzacPreferences::defaultSitesSidebarItems()
{
    return {
        {ztr("Terminal"), QStringLiteral("about:terminal")},
        {QStringLiteral("Wikipedia"), QStringLiteral("https://en.wikipedia.org")},
        {QStringLiteral("DuckDuckGo"), QStringLiteral("https://duckduckgo.com")},
        {QStringLiteral("Netzac"), QStringLiteral("https://github.com/guimaraeslucas/netzac")},
    };
}

NetzacPreferences NetzacPreferences::defaults()
{
    NetzacPreferences prefs;
    prefs.homeUrl = QStringLiteral("about:netzac");
    prefs.startupMode = StartupMode::HomePage;
    prefs.linkOpenMode = LinkOpenMode::Tabs;
    prefs.tabBarStyle = TabBarStyle::IE45Left;
    prefs.leftTabsCollapsed = false;
    prefs.defaultBrowserPrompted = false;
    prefs.welcomeShown = false;
    prefs.lastSeenWhatsNewVersion.clear();
    prefs.whatsNewSuppressed = false;
    prefs.lastUrl.clear();
    prefs.searchEngineId = QStringLiteral("duckduckgo");
    prefs.autoloadImages = true;
    prefs.enableJavaScript = true;
    prefs.rememberPasswords = true;
    prefs.showNavButtonText = true;
    prefs.showNavToolbar = true;
    prefs.showLocationToolbar = true;
    prefs.showPersonalToolbar = true;
    prefs.showStatusBar = true;
    prefs.disableGpuAcceleration = false;
    prefs.energySaverMode = false;
    prefs.devToolsDetached = false;
    prefs.enablePlatinumScrollbars = true;
    prefs.scrollbarAccent = QStringLiteral("system");
    prefs.uiTheme = UiTheme::Platinum;
    prefs.uiThemePrompted = false;
    prefs.uiFontMode = UiFontMode::NetzacDefault;
    prefs.forceCustomFonts = false;
    prefs.proportionalFontStyle = ProportionalFontStyle::SansSerif;
    prefs.serifFont.clear();
    prefs.sansSerifFont.clear();
    prefs.fixedFont.clear();
    prefs.defaultFontSize = 16;
    prefs.calm = CalmConfig();
    prefs.terminal = TerminalSettings::defaults();
    prefs.personalToolbar = defaultPersonalToolbar();
    prefs.showSitesSidebar = true;
    prefs.sitesSidebarItems = defaultSitesSidebarItems();
    prefs.mailUrl.clear();
    prefs.chatUrl.clear();
    prefs.gitUrl.clear();
    prefs.cookiePolicy = CookiePolicy::AllowAll;
    prefs.sessionCookiesOnly = false;
    prefs.cacheMode = CacheMode::Disk;
    prefs.cacheMaxMb = 50;
    prefs.proxyMode = ProxyMode::System;
    prefs.proxyType = ProxyType::Http;
    prefs.proxyHost.clear();
    prefs.proxyPort = 8080;
    prefs.userAgentPreset = defaultUserAgentPresetId();
    prefs.userAgent = defaultChromeUserAgent();
    prefs.userAgentUserSelected = false;
    prefs.uiLanguage = QString();
    prefs.acceptLanguages = QStringList();
    prefs.adBlockEnabled = false;
    prefs.adBlockSubscriptions = defaultAdBlockSubscriptions();
    prefs.autoplayMedia = false;
    for (PermissionType type : allPermissionTypes())
        prefs.defaultPermissionPolicies.insert(int(type), PermissionPolicy::Ask);
    prefs.sitePermissions.clear();
    return prefs;
}

NetzacPreferences NetzacPreferences::load()
{
    NetzacPreferences prefs = defaults();
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));

    prefs.homeUrl = s.value(QStringLiteral("navigator/homeUrl"), prefs.homeUrl).toString().trimmed();
    if (prefs.homeUrl.isEmpty())
        prefs.homeUrl = QStringLiteral("about:netzac");
    const int startupVal = qBound(0, s.value(QStringLiteral("navigator/startupMode"), int(prefs.startupMode)).toInt(), 1);
    prefs.startupMode = static_cast<StartupMode>(startupVal);
    const int linkOpenVal = qBound(0, s.value(QStringLiteral("navigator/linkOpenMode"), int(prefs.linkOpenMode)).toInt(), 1);
    prefs.linkOpenMode = static_cast<LinkOpenMode>(linkOpenVal);
    const int tabStyleVal = qBound(0, s.value(QStringLiteral("navigator/tabBarStyle"), int(prefs.tabBarStyle)).toInt(), 1);
    prefs.tabBarStyle = static_cast<TabBarStyle>(tabStyleVal);
    prefs.leftTabsCollapsed = s.value(QStringLiteral("navigator/leftTabsCollapsed"), prefs.leftTabsCollapsed).toBool();
    prefs.defaultBrowserPrompted = s.value(QStringLiteral("navigator/defaultBrowserPrompted"), prefs.defaultBrowserPrompted).toBool();
    prefs.welcomeShown = s.value(QStringLiteral("navigator/welcomeShown"), prefs.welcomeShown).toBool();
    prefs.lastSeenWhatsNewVersion = s.value(QStringLiteral("navigator/lastSeenWhatsNewVersion"), prefs.lastSeenWhatsNewVersion).toString().trimmed();
    prefs.whatsNewSuppressed = s.value(QStringLiteral("navigator/whatsNewSuppressed"), prefs.whatsNewSuppressed).toBool();
    prefs.lastUrl = s.value(QStringLiteral("navigator/lastUrl"), prefs.lastUrl).toString().trimmed();
    const QStringList rawTabs = s.value(QStringLiteral("navigator/lastTabs")).toStringList();
    for (const QString &t : rawTabs) {
        const QString clean = t.trimmed();
        if (!clean.isEmpty()
            && clean != QLatin1String("about:blank")
            && clean != QLatin1String("https://localhost/")
            && !clean.startsWith(QLatin1String("qrc:"))
            && !clean.startsWith(QLatin1String("data:"))) {
            prefs.lastTabs.append(clean);
        }
    }
    prefs.lastActiveTab = qMax(0, s.value(QStringLiteral("navigator/lastActiveTab"), 0).toInt());
    prefs.searchEngineId = s.value(QStringLiteral("navigator/searchEngine"), prefs.searchEngineId).toString();
    bool validSearchEngine = false;
    for (const auto &entry : searchEnginePresets()) {
        if (prefs.searchEngineId == QLatin1String(entry.id)) {
            validSearchEngine = true;
            break;
        }
    }
    if (!validSearchEngine)
        prefs.searchEngineId = QStringLiteral("duckduckgo");
    prefs.autoloadImages = s.value(QStringLiteral("navigator/autoloadImages"), prefs.autoloadImages).toBool();
    prefs.enableJavaScript = s.value(QStringLiteral("navigator/enableJavaScript"), prefs.enableJavaScript).toBool();
    prefs.rememberPasswords = s.value(QStringLiteral("navigator/rememberPasswords"), prefs.rememberPasswords).toBool();
    prefs.showNavButtonText = s.value(QStringLiteral("navigator/showNavButtonText"), prefs.showNavButtonText).toBool();
    prefs.showNavToolbar = s.value(QStringLiteral("navigator/showNavToolbar"), prefs.showNavToolbar).toBool();
    prefs.showLocationToolbar = s.value(QStringLiteral("navigator/showLocationToolbar"), prefs.showLocationToolbar).toBool();
    prefs.showPersonalToolbar = s.value(QStringLiteral("navigator/showPersonalToolbar"), prefs.showPersonalToolbar).toBool();
    prefs.showStatusBar = s.value(QStringLiteral("navigator/showStatusBar"), prefs.showStatusBar).toBool();
    prefs.disableGpuAcceleration = s.value(QStringLiteral("navigator/disableGpuAcceleration"), prefs.disableGpuAcceleration).toBool();
    prefs.energySaverMode = s.value(QStringLiteral("navigator/energySaverMode"), prefs.energySaverMode).toBool();
    prefs.devToolsDetached = s.value(QStringLiteral("navigator/devToolsDetached"), prefs.devToolsDetached).toBool();

    prefs.enablePlatinumScrollbars = s.value(
        QStringLiteral("appearance/enablePlatinumScrollbars"),
        prefs.enablePlatinumScrollbars).toBool();
    const QString rawAccent = s.value(
        QStringLiteral("appearance/scrollbarAccent"),
        prefs.scrollbarAccent).toString().trimmed().toLower();
    bool validAccent = false;
    for (const auto &entry : scrollbarAccentPresets()) {
        if (rawAccent == QLatin1String(entry.id)) {
            validAccent = true;
            break;
        }
    }
    prefs.scrollbarAccent = validAccent ? rawAccent : QStringLiteral("system");
    const int themeVal = qBound(
        0,
        s.value(QStringLiteral("appearance/uiTheme"), int(prefs.uiTheme)).toInt(),
        3);
    prefs.uiTheme = static_cast<UiTheme>(themeVal);
    prefs.uiThemePrompted = s.value(
        QStringLiteral("appearance/uiThemePrompted"),
        prefs.uiThemePrompted).toBool();
    if (s.contains(QStringLiteral("appearance/uiFontMode"))) {
        const int fontModeVal = qBound(
            0,
            s.value(QStringLiteral("appearance/uiFontMode"), int(prefs.uiFontMode)).toInt(),
            3);
        prefs.uiFontMode = static_cast<UiFontMode>(fontModeVal);
    } else if (s.value(QStringLiteral("appearance/useEmbeddedZacosFonts"), false).toBool()) {
        prefs.uiFontMode = UiFontMode::BundledZacos9;
    }
    prefs.forceCustomFonts = s.value(
        QStringLiteral("appearance/forceCustomFonts"),
        prefs.forceCustomFonts).toBool();
    const int propStyleVal = qBound(
        0,
        s.value(QStringLiteral("appearance/proportionalFontStyle"), int(prefs.proportionalFontStyle)).toInt(),
        1);
    prefs.proportionalFontStyle = static_cast<ProportionalFontStyle>(propStyleVal);
    prefs.serifFont = s.value(QStringLiteral("appearance/serifFont"), prefs.serifFont).toString().trimmed();
    prefs.sansSerifFont = s.value(QStringLiteral("appearance/sansSerifFont"), prefs.sansSerifFont).toString().trimmed();
    prefs.fixedFont = s.value(QStringLiteral("appearance/fixedFont"), prefs.fixedFont).toString().trimmed();
    prefs.defaultFontSize = qBound(
        8,
        s.value(QStringLiteral("appearance/defaultFontSize"), prefs.defaultFontSize).toInt(),
        36);

    const int calmJsVal = qBound(0, s.value(QStringLiteral("calm/jsDetection"), int(prefs.calm.jsDetection)).toInt(), 2);
    prefs.calm.jsDetection = static_cast<CalmJsDetection>(calmJsVal);
    const int calmLayoutVal = qBound(0, s.value(QStringLiteral("calm/layoutMode"), int(prefs.calm.layoutMode)).toInt(), 1);
    prefs.calm.layoutMode = static_cast<CalmLayoutMode>(calmLayoutVal);
    prefs.calm.removeScripts = s.value(QStringLiteral("calm/removeScripts"), prefs.calm.removeScripts).toBool();
    prefs.calm.removeIframes = s.value(QStringLiteral("calm/removeIframes"), prefs.calm.removeIframes).toBool();
    prefs.calm.removeVideos = s.value(QStringLiteral("calm/removeVideos"), prefs.calm.removeVideos).toBool();
    prefs.calm.removeAds = s.value(QStringLiteral("calm/removeAds"), prefs.calm.removeAds).toBool();
    prefs.calm.normalizeTables = s.value(QStringLiteral("calm/normalizeTables"), prefs.calm.normalizeTables).toBool();
    prefs.calm.maxImageWidth = qBound(240, s.value(QStringLiteral("calm/maxImageWidth"), prefs.calm.maxImageWidth).toInt(), 1920);
    if (s.contains(QStringLiteral("calm/excludedHosts"))) {
        QStringList parsed;
        const QStringList rawHosts = s.value(QStringLiteral("calm/excludedHosts")).toStringList();
        for (const QString &h : rawHosts) {
            const QString norm = CalmPolicy::normalizeHost(h);
            if (!norm.isEmpty() && !parsed.contains(norm))
                parsed.append(norm);
        }
        prefs.calm.excludedHosts = parsed;
    }

    if (s.contains(QStringLiteral("personalToolbar/size"))) {
        prefs.personalToolbar.clear();
        const int count = s.beginReadArray(QStringLiteral("personalToolbar"));
        for (int i = 0; i < count; ++i) {
            s.setArrayIndex(i);
            const QString title = s.value(QStringLiteral("title")).toString().trimmed();
            const QString url = s.value(QStringLiteral("url")).toString().trimmed();
            const QString icon = s.value(QStringLiteral("icon"), QStringLiteral("page")).toString().trimmed();
            const bool isFolder = s.value(QStringLiteral("isFolder"), icon == QLatin1String("folder")).toBool();

            QVector<PersonalToolbarSubItem> children;
            if (isFolder) {
                const int subCount = s.beginReadArray(QStringLiteral("children"));
                for (int j = 0; j < subCount; ++j) {
                    s.setArrayIndex(j);
                    const QString st = s.value(QStringLiteral("title")).toString().trimmed();
                    const QString su = s.value(QStringLiteral("url")).toString().trimmed();
                    if (!st.isEmpty() && !su.isEmpty())
                        children.append({st, su});
                }
                s.endArray();
            }

            if (!title.isEmpty() && (isFolder || !url.isEmpty())) {
                prefs.personalToolbar.append({
                    title,
                    isFolder ? QString() : url,
                    isFolder ? QStringLiteral("folder") : (icon.isEmpty() ? QStringLiteral("page") : icon),
                    isFolder,
                    children,
                });
            }
        }
        s.endArray();
    }

    prefs.showSitesSidebar = s.value(QStringLiteral("sitesSidebar/visible"), prefs.showSitesSidebar).toBool();
    prefs.sitesSidebarTerminalSeeded = s.value(QStringLiteral("sitesSidebar/terminalSeeded"), false).toBool();
    const bool hadCustomSidebar = s.contains(QStringLiteral("sitesSidebar/items/size"));
    if (hadCustomSidebar) {
        prefs.sitesSidebarItems.clear();
        const int count = s.beginReadArray(QStringLiteral("sitesSidebar/items"));
        for (int i = 0; i < count; ++i) {
            s.setArrayIndex(i);
            const QString title = s.value(QStringLiteral("title")).toString().trimmed();
            const QString url = s.value(QStringLiteral("url")).toString().trimmed();
            if (!title.isEmpty() && !url.isEmpty())
                prefs.sitesSidebarItems.append({title, url});
        }
        s.endArray();
        // Migrate older unmodified built-in defaults (the 4-item list with
        // Translate/Archive, or the 3-item list prior to Terminal) to the
        // updated defaults while preserving any user-customized list.
        const bool isLegacy4 = (prefs.sitesSidebarItems.size() == 4
            && prefs.sitesSidebarItems[0].url == QLatin1String("https://en.wikipedia.org")
            && prefs.sitesSidebarItems[1].url == QLatin1String("https://duckduckgo.com")
            && prefs.sitesSidebarItems[2].url == QLatin1String("https://translate.google.com")
            && prefs.sitesSidebarItems[3].url == QLatin1String("https://web.archive.org"));
        const bool isLegacy3 = (prefs.sitesSidebarItems.size() == 3
            && prefs.sitesSidebarItems[0].url == QLatin1String("https://en.wikipedia.org")
            && prefs.sitesSidebarItems[1].url == QLatin1String("https://duckduckgo.com")
            && prefs.sitesSidebarItems[2].url == QLatin1String("https://github.com/guimaraeslucas/netzac"));
        if (isLegacy4 || isLegacy3) {
            prefs.sitesSidebarItems = defaultSitesSidebarItems();
        }
    }
    if (!prefs.sitesSidebarTerminalSeeded) {
        bool hasTerminal = false;
        for (const SitesSidebarItem &item : prefs.sitesSidebarItems) {
            if (item.url.compare(QLatin1String("about:terminal"), Qt::CaseInsensitive) == 0) {
                hasTerminal = true;
                break;
            }
        }
        if (!hasTerminal) {
            prefs.sitesSidebarItems.prepend({ztr("Terminal"), QStringLiteral("about:terminal")});
            if (hadCustomSidebar) {
                s.beginWriteArray(QStringLiteral("sitesSidebar/items"), int(prefs.sitesSidebarItems.size()));
                for (int i = 0; i < prefs.sitesSidebarItems.size(); ++i) {
                    s.setArrayIndex(i);
                    s.setValue(QStringLiteral("title"), prefs.sitesSidebarItems.at(i).title);
                    s.setValue(QStringLiteral("url"), prefs.sitesSidebarItems.at(i).url);
                }
                s.endArray();
            }
        }
        prefs.sitesSidebarTerminalSeeded = true;
        s.setValue(QStringLiteral("sitesSidebar/terminalSeeded"), true);
    }

    prefs.terminal = TerminalSettings::load();

    prefs.mailUrl = s.value(QStringLiteral("quickLinks/mailUrl"), prefs.mailUrl).toString().trimmed();
    prefs.chatUrl = s.value(QStringLiteral("quickLinks/chatUrl"), prefs.chatUrl).toString().trimmed();
    prefs.gitUrl = s.value(QStringLiteral("quickLinks/gitUrl"), prefs.gitUrl).toString().trimmed();

    const int cookieVal = qBound(0, s.value(QStringLiteral("cookies/policy"), int(prefs.cookiePolicy)).toInt(), 2);
    prefs.cookiePolicy = static_cast<CookiePolicy>(cookieVal);
    prefs.sessionCookiesOnly = s.value(QStringLiteral("cookies/sessionOnly"), prefs.sessionCookiesOnly).toBool();

    const int cacheVal = qBound(0, s.value(QStringLiteral("cache/mode"), int(prefs.cacheMode)).toInt(), 2);
    prefs.cacheMode = static_cast<CacheMode>(cacheVal);
    prefs.cacheMaxMb = qBound(1, s.value(QStringLiteral("cache/maxMb"), prefs.cacheMaxMb).toInt(), 2048);

    const int proxyModeVal = qBound(0, s.value(QStringLiteral("proxy/mode"), int(prefs.proxyMode)).toInt(), 2);
    prefs.proxyMode = static_cast<ProxyMode>(proxyModeVal);
    const int proxyTypeVal = qBound(0, s.value(QStringLiteral("proxy/type"), int(prefs.proxyType)).toInt(), 1);
    prefs.proxyType = static_cast<ProxyType>(proxyTypeVal);
    prefs.proxyHost = s.value(QStringLiteral("proxy/host"), prefs.proxyHost).toString().trimmed();
    prefs.proxyPort = qBound(1, s.value(QStringLiteral("proxy/port"), prefs.proxyPort).toInt(), 65535);

    prefs.userAgentUserSelected = s.value(QStringLiteral("userAgent/userSelected"), false).toBool();
    const QString savedPreset = s.value(QStringLiteral("userAgent/preset")).toString().trimmed();
    const QString savedUa = s.value(QStringLiteral("userAgent/value")).toString().trimmed();

    QString migratedPreset;
    if (savedPreset.isEmpty()) {
        if (!savedUa.isEmpty() && !isLegacyBuiltinUa(savedUa, &migratedPreset)) {
            prefs.userAgentPreset = QStringLiteral("custom");
            prefs.userAgent = savedUa;
            prefs.userAgentUserSelected = true;
        } else {
            prefs.userAgentPreset = prefs.userAgentUserSelected && !migratedPreset.isEmpty()
                ? migratedPreset
                : defaultUserAgentPresetId();
            prefs.userAgent = userAgentForPreset(prefs.userAgentPreset);
        }
    } else if (savedPreset == QLatin1String("custom")) {
        if (isLegacyBuiltinUa(savedUa, &migratedPreset)) {
            prefs.userAgentPreset = prefs.userAgentUserSelected ? migratedPreset : defaultUserAgentPresetId();
            prefs.userAgent = userAgentForPreset(prefs.userAgentPreset);
        } else if (!savedUa.isEmpty()) {
            prefs.userAgentPreset = QStringLiteral("custom");
            prefs.userAgent = savedUa;
            prefs.userAgentUserSelected = true;
        } else {
            prefs.userAgentPreset = defaultUserAgentPresetId();
            prefs.userAgent = defaultChromeUserAgent();
            prefs.userAgentUserSelected = false;
        }
    } else {
        const QString presetUa = userAgentForPreset(savedPreset);
        if (!presetUa.isEmpty()) {
            if (!prefs.userAgentUserSelected && savedPreset == QLatin1String("chrome_linux")) {
                prefs.userAgentPreset = defaultUserAgentPresetId();
                prefs.userAgent = defaultChromeUserAgent();
            } else {
                prefs.userAgentPreset = savedPreset;
                prefs.userAgent = presetUa;
            }
        } else {
            prefs.userAgentPreset = defaultUserAgentPresetId();
            prefs.userAgent = defaultChromeUserAgent();
            prefs.userAgentUserSelected = false;
        }
    }
    if (prefs.userAgent.isEmpty()) {
        prefs.userAgentPreset = defaultUserAgentPresetId();
        prefs.userAgent = defaultChromeUserAgent();
    }

    prefs.uiLanguage = s.value(QStringLiteral("i18n/uiLanguage"), QString()).toString().trimmed();
    prefs.acceptLanguages = s.value(QStringLiteral("i18n/acceptLanguages")).toStringList();

    prefs.adBlockEnabled = s.value(QStringLiteral("adblock/enabled"), prefs.adBlockEnabled).toBool();
    if (s.contains(QStringLiteral("adblock/lists"))) {
        prefs.adBlockSubscriptions.clear();
        const QStringList rawLists = s.value(QStringLiteral("adblock/lists")).toStringList();
        for (const QString &raw : rawLists) {
            const QString url = raw.trimmed();
            if (!url.isEmpty() && !prefs.adBlockSubscriptions.contains(url))
                prefs.adBlockSubscriptions.append(url);
        }
    }

    prefs.autoplayMedia = s.value(QStringLiteral("permissions/autoplayMedia"), prefs.autoplayMedia).toBool();
    for (PermissionType type : allPermissionTypes()) {
        const QString key = QStringLiteral("permissions/default/") + permissionTypeKey(type);
        const int rawPolicy = qBound(0, s.value(key, int(PermissionPolicy::Ask)).toInt(), 2);
        prefs.defaultPermissionPolicies.insert(int(type), static_cast<PermissionPolicy>(rawPolicy));
    }
    prefs.sitePermissions = loadSitePermissions();
    return prefs;
}

void NetzacPreferences::save() const
{
    {
        QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
        s.setValue(QStringLiteral("navigator/homeUrl"), homeUrl);
        s.setValue(QStringLiteral("navigator/startupMode"), int(startupMode));
        s.setValue(QStringLiteral("navigator/linkOpenMode"), int(linkOpenMode));
        s.setValue(QStringLiteral("navigator/tabBarStyle"), int(tabBarStyle));
        s.setValue(QStringLiteral("navigator/leftTabsCollapsed"), leftTabsCollapsed);
        s.setValue(QStringLiteral("navigator/defaultBrowserPrompted"), defaultBrowserPrompted);
        s.setValue(QStringLiteral("navigator/welcomeShown"), welcomeShown);
        s.setValue(QStringLiteral("navigator/lastSeenWhatsNewVersion"), lastSeenWhatsNewVersion);
        s.setValue(QStringLiteral("navigator/whatsNewSuppressed"), whatsNewSuppressed);
        if (!lastUrl.isEmpty())
            s.setValue(QStringLiteral("navigator/lastUrl"), lastUrl);
        s.setValue(QStringLiteral("navigator/searchEngine"), searchEngineId);
        s.setValue(QStringLiteral("navigator/autoloadImages"), autoloadImages);
        s.setValue(QStringLiteral("navigator/enableJavaScript"), enableJavaScript);
        s.setValue(QStringLiteral("navigator/rememberPasswords"), rememberPasswords);
        s.setValue(QStringLiteral("navigator/showNavButtonText"), showNavButtonText);
        s.setValue(QStringLiteral("navigator/showNavToolbar"), showNavToolbar);
        s.setValue(QStringLiteral("navigator/showLocationToolbar"), showLocationToolbar);
        s.setValue(QStringLiteral("navigator/showPersonalToolbar"), showPersonalToolbar);
        s.setValue(QStringLiteral("navigator/showStatusBar"), showStatusBar);
        s.setValue(QStringLiteral("navigator/disableGpuAcceleration"), disableGpuAcceleration);
        s.setValue(QStringLiteral("navigator/energySaverMode"), energySaverMode);
        s.setValue(QStringLiteral("navigator/devToolsDetached"), devToolsDetached);

        s.setValue(QStringLiteral("appearance/enablePlatinumScrollbars"), enablePlatinumScrollbars);
        s.setValue(QStringLiteral("appearance/scrollbarAccent"), scrollbarAccent);
        s.setValue(QStringLiteral("appearance/uiTheme"), int(uiTheme));
        s.setValue(QStringLiteral("appearance/uiThemePrompted"), uiThemePrompted);
        s.setValue(QStringLiteral("appearance/uiFontMode"), int(uiFontMode));
        s.remove(QStringLiteral("appearance/useEmbeddedZacosFonts"));
        s.setValue(QStringLiteral("appearance/forceCustomFonts"), forceCustomFonts);
        s.setValue(QStringLiteral("appearance/proportionalFontStyle"), int(proportionalFontStyle));
        s.setValue(QStringLiteral("appearance/serifFont"), serifFont);
        s.setValue(QStringLiteral("appearance/sansSerifFont"), sansSerifFont);
        s.setValue(QStringLiteral("appearance/fixedFont"), fixedFont);
        s.setValue(QStringLiteral("appearance/defaultFontSize"), defaultFontSize);

        s.setValue(QStringLiteral("calm/jsDetection"), int(calm.jsDetection));
        s.setValue(QStringLiteral("calm/layoutMode"), int(calm.layoutMode));
        s.setValue(QStringLiteral("calm/removeScripts"), calm.removeScripts);
        s.setValue(QStringLiteral("calm/removeIframes"), calm.removeIframes);
        s.setValue(QStringLiteral("calm/removeVideos"), calm.removeVideos);
        s.setValue(QStringLiteral("calm/removeAds"), calm.removeAds);
        s.setValue(QStringLiteral("calm/normalizeTables"), calm.normalizeTables);
        s.setValue(QStringLiteral("calm/maxImageWidth"), calm.maxImageWidth);
        s.setValue(QStringLiteral("calm/excludedHosts"), calm.excludedHosts);

        s.beginWriteArray(QStringLiteral("personalToolbar"), int(personalToolbar.size()));
        for (int i = 0; i < personalToolbar.size(); ++i) {
            s.setArrayIndex(i);
            const PersonalToolbarItem &entry = personalToolbar.at(i);
            s.setValue(QStringLiteral("title"), entry.title);
            s.setValue(QStringLiteral("url"), entry.url);
            s.setValue(QStringLiteral("icon"), entry.icon);
            s.setValue(QStringLiteral("isFolder"), entry.isFolder);
            if (entry.isFolder) {
                s.beginWriteArray(QStringLiteral("children"), int(entry.children.size()));
                for (int j = 0; j < entry.children.size(); ++j) {
                    s.setArrayIndex(j);
                    s.setValue(QStringLiteral("title"), entry.children.at(j).title);
                    s.setValue(QStringLiteral("url"), entry.children.at(j).url);
                }
                s.endArray();
            }
        }
        s.endArray();

        s.setValue(QStringLiteral("sitesSidebar/visible"), showSitesSidebar);
        s.setValue(QStringLiteral("sitesSidebar/terminalSeeded"), sitesSidebarTerminalSeeded);
        s.beginWriteArray(QStringLiteral("sitesSidebar/items"), int(sitesSidebarItems.size()));
        for (int i = 0; i < sitesSidebarItems.size(); ++i) {
            s.setArrayIndex(i);
            s.setValue(QStringLiteral("title"), sitesSidebarItems.at(i).title);
            s.setValue(QStringLiteral("url"), sitesSidebarItems.at(i).url);
        }
        s.endArray();

        s.setValue(QStringLiteral("quickLinks/mailUrl"), mailUrl);
        s.setValue(QStringLiteral("quickLinks/chatUrl"), chatUrl);
        s.setValue(QStringLiteral("quickLinks/gitUrl"), gitUrl);

        s.setValue(QStringLiteral("cookies/policy"), int(cookiePolicy));
        s.setValue(QStringLiteral("cookies/sessionOnly"), sessionCookiesOnly);

        s.setValue(QStringLiteral("cache/mode"), int(cacheMode));
        s.setValue(QStringLiteral("cache/maxMb"), cacheMaxMb);

        s.setValue(QStringLiteral("proxy/mode"), int(proxyMode));
        s.setValue(QStringLiteral("proxy/type"), int(proxyType));
        s.setValue(QStringLiteral("proxy/host"), proxyHost);
        s.setValue(QStringLiteral("proxy/port"), proxyPort);

        s.setValue(QStringLiteral("userAgent/preset"), userAgentPreset);
        s.setValue(QStringLiteral("userAgent/value"), userAgent);
        s.setValue(QStringLiteral("userAgent/userSelected"), userAgentUserSelected);

        s.setValue(QStringLiteral("i18n/uiLanguage"), uiLanguage.trimmed());
        s.setValue(QStringLiteral("i18n/acceptLanguages"), acceptLanguages);

        s.setValue(QStringLiteral("adblock/enabled"), adBlockEnabled);
        s.setValue(QStringLiteral("adblock/lists"), adBlockSubscriptions);

        s.setValue(QStringLiteral("permissions/autoplayMedia"), autoplayMedia);
        for (PermissionType type : allPermissionTypes()) {
            const QString key = QStringLiteral("permissions/default/") + permissionTypeKey(type);
            s.setValue(key, int(defaultPolicyFor(type)));
        }

        s.setValue(QStringLiteral("terminal/executable"), terminal.executable.trimmed());
        s.setValue(QStringLiteral("terminal/flags"), terminal.flags);
        s.setValue(QStringLiteral("terminal/fontFamily"), terminal.fontFamily.trimmed());
        s.setValue(QStringLiteral("terminal/fontSize"), qBound(8, terminal.fontSize, 32));
    }
    saveSitePermissions(sitePermissions);
}

bool NetzacPreferences::isGpuAccelerationDisabled()
{
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    return s.value(QStringLiteral("navigator/disableGpuAcceleration"), false).toBool();
}

namespace {

enum PendingClearFlag : int {
    PendingBrowsingHistory = 1 << 0,
    PendingCookiesAndSiteData = 1 << 1,
    PendingDownloadHistory = 1 << 2,
    PendingChromiumCaches = 1 << 3,
    PendingSitePermissions = 1 << 4,
};

QString netzacProfileStoragePath()
{
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataDir.isEmpty())
        dataDir = QDir::homePath() + QStringLiteral("/.local/share");
    return dataDir + QStringLiteral("/zacos9/netzac/profile");
}

QString netzacProfileCachePath()
{
    QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (cacheDir.isEmpty())
        cacheDir = QDir::homePath() + QStringLiteral("/.cache");
    return cacheDir + QStringLiteral("/zacos9/netzac/cache");
}

void removeEntryPath(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        QDir(path).removeRecursively();
    else if (fi.exists() || fi.isSymLink())
        QFile::remove(path);
}

void removeRelativeEntries(const QString &baseDir, std::initializer_list<const char *> names)
{
    for (const char *name : names)
        removeEntryPath(baseDir + QLatin1Char('/') + QString::fromLatin1(name));
}

}  // namespace

void NetzacPreferences::resetAll()
{
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    const QString settingsFile = s.fileName();
    s.clear();
    s.sync();
    if (!settingsFile.isEmpty())
        QFile::remove(settingsFile);

    QFile::remove(BookmarkStorage::defaultFilePath());
    BookmarkStorage::save(BookmarkStorage::defaultBookmarks());
    HistoryStorage::save({});
    PasswordStorage::clearAll();

    if (QWebEngineProfile *profile = netzacProfile()) {
        if (QWebEngineCookieStore *cookies = profile->cookieStore())
            cookies->deleteAllCookies();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        for (const QWebEnginePermission &perm : profile->listAllPermissions())
            perm.reset();
#endif
        profile->clearHttpCache();
    }
    defaults().save();
}

void NetzacPreferences::clearBrowsingData(
    const ClearBrowsingDataOptions &options,
    QWebEngineProfile *extraProfile)
{
    if (!options.anySelected())
        return;

    QVector<QWebEngineProfile *> profiles;
    if (QWebEngineProfile *mainProf = netzacProfile())
        profiles.append(mainProf);
    if (extraProfile && !profiles.contains(extraProfile))
        profiles.append(extraProfile);

    int pendingMask = 0;

    if (options.clearBrowsingHistory) {
        HistoryStorage::save({});
        QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
        s.remove(QStringLiteral("navigator/lastUrl"));
        s.remove(QStringLiteral("navigator/lastTabs"));
        s.remove(QStringLiteral("navigator/lastActiveTab"));
        s.sync();

        for (QWebEngineProfile *profile : profiles)
            profile->clearAllVisitedLinks();
        pendingMask |= PendingBrowsingHistory;
    }

    if (options.clearCookies) {
        for (QWebEngineProfile *profile : profiles) {
            if (QWebEngineCookieStore *cookies = profile->cookieStore()) {
                cookies->deleteAllCookies();
                cookies->deleteSessionCookies();
            }
        }
        pendingMask |= PendingCookiesAndSiteData;
    }

    if (options.clearDownloadHistory)
        pendingMask |= PendingDownloadHistory;

    if (options.clearCache) {
        for (QWebEngineProfile *profile : profiles)
            profile->clearHttpCache();
        pendingMask |= PendingChromiumCaches;
    }

    if (options.clearPasswords)
        PasswordStorage::clearAll();

    if (options.clearSitePermissions) {
        saveSitePermissions({});
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        for (QWebEngineProfile *profile : profiles) {
            for (const QWebEnginePermission &perm : profile->listAllPermissions())
                perm.reset();
        }
#endif
        pendingMask |= PendingSitePermissions;
    }

    if (pendingMask != 0) {
        QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
        const int existingMask = s.value(QStringLiteral("privacy/pendingClearMask"), 0).toInt();
        s.setValue(QStringLiteral("privacy/pendingClearMask"), existingMask | pendingMask);
        s.sync();
    }
}

void NetzacPreferences::applyPendingProfileCleanup()
{
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    const int mask = s.value(QStringLiteral("privacy/pendingClearMask"), 0).toInt();
    if (mask == 0)
        return;

    s.remove(QStringLiteral("privacy/pendingClearMask"));
    s.sync();

    const QString storagePath = netzacProfileStoragePath();
    const QString cachePath = netzacProfileCachePath();

    if (mask & PendingBrowsingHistory) {
        removeRelativeEntries(storagePath, {
            "History",
            "History-journal",
            "Visited Links",
            "Favicons",
            "Favicons-journal",
            "Top Sites",
            "Top Sites-journal",
        });
    }

    if (mask & PendingCookiesAndSiteData) {
        removeRelativeEntries(storagePath, {
            "Cookies",
            "Cookies-journal",
            "Local Storage",
            "Session Storage",
            "IndexedDB",
            "Service Worker",
            "File System",
            "blob_storage",
            "WebStorage",
            "SharedStorage",
            "SharedStorage-wal",
            "InterestGroups",
            "InterestGroups-journal",
            "Trust Tokens",
            "Trust Tokens-journal",
            "shared_proto_db",
            "Network Persistent State",
            "TransportSecurity",
            "QuotaManager",
            "QuotaManager-journal",
            "Storage",
            "Network/Cookies",
            "Network/Cookies-journal",
            "Network/Network Persistent State",
            "Network/TransportSecurity",
            "Network/Trust Tokens",
            "Network/Trust Tokens-journal",
        });
    }

    if (mask & PendingDownloadHistory) {
        removeRelativeEntries(storagePath, {
            "History",
            "History-journal",
            "DownloadMetadata",
        });
    }

    if (mask & PendingChromiumCaches) {
        const QDir cacheDir(cachePath);
        if (cacheDir.exists()) {
            const QFileInfoList entries = cacheDir.entryInfoList(
                QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden);
            for (const QFileInfo &entry : entries)
                removeEntryPath(entry.absoluteFilePath());
        }
        removeRelativeEntries(storagePath, {
            "Cache",
            "Code Cache",
            "GPUCache",
            "DawnCache",
            "DawnGraphiteCache",
            "DawnWebGPUCache",
            "GraphiteDawnCache",
            "GrShaderCache",
            "ShaderCache",
            "Shared Dictionary",
            "VideoDecodeStats",
            "Favicons",
            "Favicons-journal",
        });
    }

    if (mask & PendingSitePermissions) {
        removeRelativeEntries(storagePath, {
            "permissions.json",
        });
    }
}

void NetzacPreferences::saveLastUrl(const QString &url)
{
    const QString clean = url.trimmed();
    if (clean.isEmpty()
        || clean == QLatin1String("about:blank")
        || clean == QLatin1String("https://localhost/")
        || clean.startsWith(QLatin1String("qrc:"))
        || clean.startsWith(QLatin1String("data:"))) {
        return;
    }
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    s.setValue(QStringLiteral("navigator/lastUrl"), clean);
}

void NetzacPreferences::saveLastTabs(const QStringList &urls, int activeIndex)
{
    QStringList cleaned;
    int mappedActive = 0;
    for (int i = 0; i < urls.size(); ++i) {
        const QString clean = urls.at(i).trimmed();
        if (clean.isEmpty()
            || clean == QLatin1String("about:blank")
            || clean == QLatin1String("https://localhost/")
            || clean.startsWith(QLatin1String("qrc:"))
            || clean.startsWith(QLatin1String("data:"))) {
            continue;
        }
        if (i == activeIndex)
            mappedActive = cleaned.size();
        cleaned.append(clean);
    }
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    s.setValue(QStringLiteral("navigator/lastTabs"), cleaned);
    s.setValue(QStringLiteral("navigator/lastActiveTab"), mappedActive);
    if (!cleaned.isEmpty() && mappedActive >= 0 && mappedActive < cleaned.size())
        s.setValue(QStringLiteral("navigator/lastUrl"), cleaned.at(mappedActive));
}

#if defined(Q_OS_WIN)
namespace {

QString readWinRegString(HKEY root, const wchar_t *subKey, const wchar_t *valueName)
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return {};

    DWORD type = 0;
    DWORD bytes = 0;
    QString result;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ)
        && bytes >= sizeof(wchar_t)) {
        std::wstring buf(bytes / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(&buf[0]), &bytes)
            == ERROR_SUCCESS) {
            while (!buf.empty() && buf.back() == L'\0')
                buf.pop_back();
            result = QString::fromStdWString(buf);
        }
    }
    RegCloseKey(hKey);
    return result;
}

bool writeWinRegString(HKEY root, const wchar_t *subKey, const wchar_t *valueName, const QString &value)
{
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr)
        != ERROR_SUCCESS) {
        return false;
    }
    const std::wstring wval = value.toStdWString();
    const DWORD bytes = static_cast<DWORD>((wval.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(
        hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE *>(wval.c_str()), bytes);
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

} // namespace
#endif

#if !defined(Q_OS_WIN)
namespace {

bool runningInsideFlatpak()
{
    return QFileInfo::exists(QStringLiteral("/.flatpak-info"))
        || !qEnvironmentVariableIsEmpty("FLATPAK_ID");
}

QString flatpakSpawnExecutable()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("flatpak-spawn"));
    if (!found.isEmpty())
        return found;
    const QString fallback = QStringLiteral("/usr/bin/flatpak-spawn");
    return QFileInfo::exists(fallback) ? fallback : QString();
}

QString targetDesktopEntryId()
{
    if (runningInsideFlatpak()) {
        QString id = qEnvironmentVariable("FLATPAK_ID").trimmed();
        if (id.isEmpty())
            id = QStringLiteral(NETZAC_FLATPAK_APP_ID);
        if (!id.endsWith(QLatin1String(".desktop")))
            id += QStringLiteral(".desktop");
        return id;
    }
    return QStringLiteral("netzac.desktop");
}

bool matchesNetzacDesktopId(const QString &candidate)
{
    const QString clean = candidate.trimmed();
    if (clean.isEmpty())
        return false;
    if (runningInsideFlatpak())
        return clean == targetDesktopEntryId();
    return clean == QLatin1String("netzac.desktop")
        || clean == QStringLiteral(NETZAC_FLATPAK_APP_ID ".desktop");
}

bool runHostCommand(
    const QString &program,
    const QStringList &args,
    int timeoutMs,
    QString *stdoutOut = nullptr)
{
    QProcess proc;
    if (runningInsideFlatpak()) {
        const QString spawn = flatpakSpawnExecutable();
        if (spawn.isEmpty())
            return false;
        QStringList spawnArgs;
        spawnArgs << QStringLiteral("--host") << program;
        spawnArgs.append(args);
        proc.start(spawn, spawnArgs);
    } else {
        proc.start(program, args);
    }

    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        return false;
    }
    if (stdoutOut)
        *stdoutOut = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QString hostMimeappsPath()
{
    if (runningInsideFlatpak())
        return QDir::homePath() + QStringLiteral("/.config/mimeapps.list");
    QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (cfgDir.isEmpty())
        cfgDir = QDir::homePath() + QStringLiteral("/.config");
    return cfgDir + QStringLiteral("/mimeapps.list");
}

QString readMimeappsDefault(const QString &mimeType)
{
    QFile f(hostMimeappsPath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};

    bool inDefaultSection = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            inDefaultSection = (line == QLatin1String("[Default Applications]"));
            continue;
        }
        if (!inDefaultSection)
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && line.left(eq).trimmed() == mimeType)
            return line.mid(eq + 1).section(QLatin1Char(';'), 0, 0).trimmed();
    }
    return {};
}

bool writeMimeappsDefaults(const QString &desktopId, const QStringList &mimeTypes)
{
    const QString path = hostMimeappsPath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QStringList lines;
    {
        QFile inFile(path);
        if (inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            while (!inFile.atEnd()) {
                QString line = QString::fromUtf8(inFile.readLine());
                while (line.endsWith(QLatin1Char('\n')) || line.endsWith(QLatin1Char('\r')))
                    line.chop(1);
                lines.append(line);
            }
        }
    }

    QStringList outLines;
    outLines.reserve(lines.size() + mimeTypes.size() + 2);
    QStringList writtenKeys;
    bool foundDefaultSection = false;
    bool inDefaultSection = false;

    const auto appendMissingDefaults = [&]() {
        for (const QString &mime : mimeTypes) {
            if (!writtenKeys.contains(mime)) {
                outLines.append(mime + QLatin1Char('=') + desktopId);
                writtenKeys.append(mime);
            }
        }
    };

    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            if (inDefaultSection)
                appendMissingDefaults();
            inDefaultSection = (trimmed == QLatin1String("[Default Applications]"));
            if (inDefaultSection)
                foundDefaultSection = true;
            outLines.append(line);
            continue;
        }
        if (inDefaultSection && !trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))) {
            const int eq = trimmed.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString key = trimmed.left(eq).trimmed();
                if (mimeTypes.contains(key)) {
                    if (!writtenKeys.contains(key)) {
                        outLines.append(key + QLatin1Char('=') + desktopId);
                        writtenKeys.append(key);
                    }
                    continue;
                }
            }
        }
        outLines.append(line);
    }

    if (inDefaultSection) {
        appendMissingDefaults();
    } else if (!foundDefaultSection) {
        if (!outLines.isEmpty() && !outLines.last().isEmpty())
            outLines.append(QString());
        outLines.append(QStringLiteral("[Default Applications]"));
        appendMissingDefaults();
    }

    QFile outFile(path);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return false;
    for (const QString &line : outLines) {
        outFile.write(line.toUtf8());
        outFile.write("\n");
    }
    return true;
}

}  // namespace
#endif

void NetzacPreferences::ensureDesktopEntryRegistered()
{
#if defined(Q_OS_WIN)
    const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if (exePath.isEmpty())
        return;

    const QString openCmd = QStringLiteral("\"") + exePath + QStringLiteral("\" \"%1\"");
    const QString capPath = QStringLiteral("Software\\Clients\\StartMenuInternet\\Netzac Navigator\\Capabilities");

    const QString hklmReg = readWinRegString(
        HKEY_LOCAL_MACHINE, L"Software\\RegisteredApplications", L"Netzac Navigator");
    const QString hklmCmd = readWinRegString(
        HKEY_LOCAL_MACHINE, L"Software\\Classes\\NetzacHTML\\shell\\open\\command", nullptr);
    if (hklmReg.compare(capPath, Qt::CaseInsensitive) == 0
        && hklmCmd.compare(openCmd, Qt::CaseInsensitive) == 0) {
        return;
    }

    const QString hkcuReg = readWinRegString(
        HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"Netzac Navigator");
    const QString hkcuCmd = readWinRegString(
        HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\shell\\open\\command", nullptr);
    if (hkcuReg.compare(capPath, Qt::CaseInsensitive) == 0
        && hkcuCmd.compare(openCmd, Qt::CaseInsensitive) == 0) {
        return;
    }

    const QString exeDir = QDir::toNativeSeparators(QFileInfo(exePath).absolutePath());
    const QString iconRef = exePath + QStringLiteral(",0");
    const QString appName = QStringLiteral("Netzac Navigator");
    const QString appDesc = QStringLiteral("Netzac web browser");
    const QString progId = QStringLiteral("NetzacHTML");

    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\zacos9-netzac.exe",
        nullptr,
        exePath);
    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\zacos9-netzac.exe",
        L"Path",
        exeDir);

    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\Netzac Navigator", nullptr, appName);
    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\DefaultIcon",
        nullptr,
        iconRef);
    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\shell\\open\\command",
        nullptr,
        QStringLiteral("\"") + exePath + QStringLiteral("\""));

    const wchar_t *capKey = L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\Capabilities";
    writeWinRegString(HKEY_CURRENT_USER, capKey, L"ApplicationName", appName);
    writeWinRegString(HKEY_CURRENT_USER, capKey, L"ApplicationDescription", appDesc);
    writeWinRegString(HKEY_CURRENT_USER, capKey, L"ApplicationIcon", iconRef);

    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\Capabilities\\Startmenu",
        L"StartMenuInternet",
        appName);

    const wchar_t *fileAssocKey =
        L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\Capabilities\\FileAssociations";
    writeWinRegString(HKEY_CURRENT_USER, fileAssocKey, L".htm", progId);
    writeWinRegString(HKEY_CURRENT_USER, fileAssocKey, L".html", progId);
    writeWinRegString(HKEY_CURRENT_USER, fileAssocKey, L".shtml", progId);
    writeWinRegString(HKEY_CURRENT_USER, fileAssocKey, L".xhtml", progId);

    const wchar_t *urlAssocKey =
        L"Software\\Clients\\StartMenuInternet\\Netzac Navigator\\Capabilities\\URLAssociations";
    writeWinRegString(HKEY_CURRENT_USER, urlAssocKey, L"http", progId);
    writeWinRegString(HKEY_CURRENT_USER, urlAssocKey, L"https", progId);

    writeWinRegString(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"Netzac Navigator", capPath);

    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML", nullptr, QStringLiteral("Netzac HTML Document"));
    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\Application", L"ApplicationName", appName);
    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\Application", L"ApplicationDescription", appDesc);
    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\Application", L"ApplicationIcon", iconRef);
    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\DefaultIcon", nullptr, iconRef);
    writeWinRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NetzacHTML\\shell\\open\\command", nullptr, openCmd);

    writeWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Classes\\Applications\\zacos9-netzac.exe\\shell\\open\\command",
        nullptr,
        openCmd);

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return;
#else
    if (runningInsideFlatpak())
        return;

    QString userApps = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (userApps.isEmpty())
        userApps = QDir::homePath() + QStringLiteral("/.local/share/applications");

    const QString userDesktop = userApps + QStringLiteral("/netzac.desktop");
    const QString legacyDesktop = userApps + QStringLiteral("/zacos9-netzac.desktop");
    if (QFileInfo::exists(legacyDesktop))
        QFile::remove(legacyDesktop);

    const bool inPath = !QStandardPaths::findExecutable(QStringLiteral("zacos9-netzac")).isEmpty();
    const bool hasSystemDesktop =
        QFileInfo::exists(QStringLiteral("/usr/share/applications/netzac.desktop"))
        || QFileInfo::exists(QStringLiteral("/usr/local/share/applications/netzac.desktop"));

    if (inPath && hasSystemDesktop && !QFileInfo::exists(userDesktop))
        return;

    const QString exePath = QCoreApplication::applicationFilePath();
    const QString execLine = exePath.isEmpty()
        ? QStringLiteral("netzac %u")
        : (QStringLiteral("\"") + exePath + QStringLiteral("\" %u"));

    QDir().mkpath(userApps);
    QFile f(userDesktop);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        QTextStream out(&f);
        out << "[Desktop Entry]\n"
            << "Type=Application\n"
            << "Name=Netzac\n"
            << "Comment=Browse the World Wide Web in classic Platinum style\n"
            << "Exec=" << execLine << "\n"
            << "Icon=netzac\n"
            << "StartupWMClass=Netzac Navigator\n"
            << "Terminal=false\n"
            << "Categories=Network;WebBrowser;\n"
            << "MimeType=text/html;text/xml;application/xhtml+xml;x-scheme-handler/http;x-scheme-handler/https;x-scheme-handler/about;\n";
        f.close();
    }

    if (QDir(userApps).exists())
        QProcess::execute(QStringLiteral("update-desktop-database"), {userApps});
#endif
}

bool NetzacPreferences::isDefaultBrowser()
{
#if defined(Q_OS_WIN)
    const QString httpProgId = readWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice",
        L"ProgId");
    const QString httpsProgId = readWinRegString(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice",
        L"ProgId");
    if (httpProgId.compare(QLatin1String("NetzacHTML"), Qt::CaseInsensitive) != 0)
        return false;
    return httpsProgId.isEmpty()
        || httpsProgId.compare(QLatin1String("NetzacHTML"), Qt::CaseInsensitive) == 0;
#else
    bool queriedAny = false;
    QString out;
    if (runHostCommand(
            QStringLiteral("xdg-settings"),
            {QStringLiteral("get"), QStringLiteral("default-web-browser")},
            2000,
            &out)
        && !out.isEmpty()) {
        queriedAny = true;
        if (matchesNetzacDesktopId(out))
            return true;
    }

    out.clear();
    if (runHostCommand(
            QStringLiteral("xdg-mime"),
            {QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("x-scheme-handler/http")},
            2000,
            &out)
        && !out.isEmpty()) {
        queriedAny = true;
        if (matchesNetzacDesktopId(out))
            return true;
    }

    if (!queriedAny && matchesNetzacDesktopId(readMimeappsDefault(QStringLiteral("x-scheme-handler/http"))))
        return true;

    return false;
#endif
}

bool NetzacPreferences::setAsDefaultBrowser()
{
#if defined(Q_OS_WIN)
    ensureDesktopEntryRegistered();
    const HINSTANCE res = ShellExecuteW(
        nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(res) > 32;
#else
    ensureDesktopEntryRegistered();

    const QString desktopId = targetDesktopEntryId();
    const QStringList mimeTypes = {
        QStringLiteral("x-scheme-handler/http"),
        QStringLiteral("x-scheme-handler/https"),
        QStringLiteral("text/html"),
        QStringLiteral("application/xhtml+xml"),
    };

    bool ok = runHostCommand(
        QStringLiteral("xdg-settings"),
        {QStringLiteral("set"), QStringLiteral("default-web-browser"), desktopId},
        3000);

    QStringList mimeArgs;
    mimeArgs << QStringLiteral("default") << desktopId;
    mimeArgs.append(mimeTypes);
    if (runHostCommand(QStringLiteral("xdg-mime"), mimeArgs, 3000))
        ok = true;

    if (!runningInsideFlatpak()) {
        const QString userApps = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        if (!userApps.isEmpty() && QDir(userApps).exists())
            QProcess::execute(QStringLiteral("update-desktop-database"), {userApps});
    }

    if (!ok || !isDefaultBrowser()) {
        if (writeMimeappsDefaults(desktopId, mimeTypes))
            ok = true;
    }

    return ok || isDefaultBrowser();
#endif
}

namespace {

QStringList passwordCandidateHosts(const QString &host)
{
    const QString clean = host.trimmed().toLower();
    if (clean.isEmpty())
        return {};
    QStringList hosts{clean};
    if (clean.startsWith(QLatin1String("www.")) && clean.size() > 4)
        hosts.append(clean.mid(4));
    else if (!clean.startsWith(QLatin1String("www.")))
        hosts.append(QStringLiteral("www.") + clean);
    return hosts;
}

#if !defined(Q_OS_WIN)
QString lookupSecretForUser(const QString &host, const QString &username)
{
    QProcess proc;
    proc.start(
        QStringLiteral("secret-tool"),
        {
            QStringLiteral("lookup"),
            QStringLiteral("application"), QStringLiteral("netzac"),
            QStringLiteral("origin"), host,
            QStringLiteral("username"), username,
        });
    if (!proc.waitForFinished(2500) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return QString();
    return QString::fromUtf8(proc.readAllStandardOutput());
}
#endif

}  // namespace

bool PasswordStorage::isAvailable()
{
#if defined(Q_OS_WIN)
    return true;
#else
    return !QStandardPaths::findExecutable(QStringLiteral("secret-tool")).isEmpty();
#endif
}

bool PasswordStorage::saveCredential(const QString &host, const QString &username, const QString &password)
{
    const QString cleanHost = host.trimmed().toLower();
    const QString cleanUser = username.trimmed();
    if (cleanHost.isEmpty() || cleanUser.isEmpty() || password.isEmpty() || !isAvailable())
        return false;

#if defined(Q_OS_WIN)
    const QString target = QStringLiteral("Netzac/%1/%2").arg(cleanHost, cleanUser);
    std::wstring wTarget = target.toStdWString();
    std::wstring wUser = cleanUser.toStdWString();
    const QByteArray utf8Pass = password.toUtf8();

    CREDENTIALW cred{};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = wTarget.data();
    cred.CredentialBlobSize = DWORD(utf8Pass.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(utf8Pass.constData()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = wUser.data();
    return CredWriteW(&cred, 0) == TRUE;
#else
    QProcess proc;
    proc.start(
        QStringLiteral("secret-tool"),
        {
            QStringLiteral("store"),
            QStringLiteral("--label=Netzac (%1)").arg(cleanHost),
            QStringLiteral("application"), QStringLiteral("netzac"),
            QStringLiteral("origin"), cleanHost,
            QStringLiteral("username"), cleanUser,
        });
    if (!proc.waitForStarted(1500))
        return false;
    proc.write(password.toUtf8());
    proc.closeWriteChannel();
    return proc.waitForFinished(3000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
#endif
}

QVector<PasswordStorage::Credential> PasswordStorage::lookupCredentials(const QString &host)
{
    QVector<Credential> results;
    const QStringList candidates = passwordCandidateHosts(host);
    if (candidates.isEmpty() || !isAvailable())
        return results;

    const auto appendUnique = [&results](const QString &user, const QString &pass) {
        if (user.isEmpty() || pass.isEmpty())
            return;
        for (const Credential &existing : results) {
            if (existing.username == user && existing.password == pass)
                return;
        }
        results.append({user, pass});
    };

#if defined(Q_OS_WIN)
    for (const QString &candidate : candidates) {
        const QString filter = QStringLiteral("Netzac/%1/*").arg(candidate);
        std::wstring wFilter = filter.toStdWString();
        DWORD count = 0;
        PCREDENTIALW *creds = nullptr;
        if (!CredEnumerateW(wFilter.c_str(), 0, &count, &creds) || !creds)
            continue;
        for (DWORD i = 0; i < count; ++i) {
            const CREDENTIALW *c = creds[i];
            if (!c)
                continue;
            QString user = c->UserName ? QString::fromWCharArray(c->UserName).trimmed() : QString();
            if (user.isEmpty() && c->TargetName) {
                const QString t = QString::fromWCharArray(c->TargetName);
                const int slash = t.lastIndexOf(QLatin1Char('/'));
                if (slash >= 0)
                    user = t.mid(slash + 1).trimmed();
            }
            const QString pass = (c->CredentialBlob && c->CredentialBlobSize > 0)
                ? QString::fromUtf8(reinterpret_cast<const char *>(c->CredentialBlob), int(c->CredentialBlobSize))
                : QString();
            appendUnique(user, pass);
        }
        CredFree(creds);
    }
#else
    for (const QString &candidate : candidates) {
        auto runSearch = [&candidate](bool withUnlock, QString *outText, QString *errText) {
            QProcess proc;
            QStringList args{QStringLiteral("search"), QStringLiteral("--all")};
            if (withUnlock)
                args << QStringLiteral("--unlock");
            args << QStringLiteral("application") << QStringLiteral("netzac")
                 << QStringLiteral("origin") << candidate;
            proc.start(QStringLiteral("secret-tool"), args);
            if (!proc.waitForFinished(2500) || proc.exitStatus() != QProcess::NormalExit)
                return false;
            *outText = QString::fromUtf8(proc.readAllStandardOutput());
            *errText = QString::fromUtf8(proc.readAllStandardError());
            if (outText->isEmpty() && proc.exitCode() == 0)
                return true;
            return proc.exitCode() == 0;
        };

        QString output;
        QString err;
        if (!runSearch(true, &output, &err)) {
            if (err.contains(QStringLiteral("--unlock"), Qt::CaseInsensitive)
                || err.contains(QStringLiteral("unknown"), Qt::CaseInsensitive)) {
                if (!runSearch(false, &output, &err))
                    continue;
            } else {
                continue;
            }
        }
        // Some secret-tool versions write search output to stderr.
        if (output.trimmed().isEmpty() && !err.trimmed().isEmpty())
            output = err;

        QString blockUser;
        QString blockPass;
        const auto flushBlock = [&]() {
            if (blockUser.isEmpty())
                return;
            if (blockPass.isEmpty())
                blockPass = lookupSecretForUser(candidate, blockUser);
            appendUnique(blockUser, blockPass);
            blockUser.clear();
            blockPass.clear();
        };

        const QStringList lines = output.split(QLatin1Char('\n'));
        for (QString rawLine : lines) {
            if (rawLine.endsWith(QLatin1Char('\r')))
                rawLine.chop(1);
            const QString trimmed = rawLine.trimmed();
            if (trimmed.startsWith(QLatin1Char('['))) {
                flushBlock();
                continue;
            }
            if (trimmed.startsWith(QLatin1String("attribute.username = "))) {
                blockUser = trimmed.mid(21).trimmed();
            } else if (trimmed.startsWith(QLatin1String("secret = "))) {
                const int idx = rawLine.indexOf(QLatin1String("secret = "));
                if (idx >= 0)
                    blockPass = rawLine.mid(idx + 9);
            }
        }
        flushBlock();
    }
#endif
    return results;
}

bool PasswordStorage::lookupCredential(const QString &host, Credential *out)
{
    if (!out)
        return false;
    const QVector<Credential> all = lookupCredentials(host);
    if (all.isEmpty())
        return false;
    *out = all.first();
    return true;
}

void PasswordStorage::clearAll()
{
    if (!isAvailable())
        return;
#if defined(Q_OS_WIN)
    DWORD count = 0;
    PCREDENTIALW *creds = nullptr;
    if (CredEnumerateW(L"Netzac/*", 0, &count, &creds) && creds) {
        for (DWORD i = 0; i < count; ++i) {
            if (creds[i] && creds[i]->TargetName)
                CredDeleteW(creds[i]->TargetName, CRED_TYPE_GENERIC, 0);
        }
        CredFree(creds);
    }
#else
    QProcess::execute(
        QStringLiteral("secret-tool"),
        {QStringLiteral("clear"), QStringLiteral("application"), QStringLiteral("netzac")});
#endif
}

QWebEngineProfile *netzacProfile()
{
    static QPointer<QWebEngineProfile> s_profile;
    if (!s_profile) {
        s_profile = new QWebEngineProfile(
            QStringLiteral("netzac"), QCoreApplication::instance());
        s_profile->installUrlSchemeHandler(
            QByteArrayLiteral("netzac-asset"), new NetzacAssetSchemeHandler(s_profile));
        QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (dataDir.isEmpty())
            dataDir = QDir::homePath() + QStringLiteral("/.local/share");
        const QString storagePath = dataDir + QStringLiteral("/zacos9/netzac/profile");
        QDir().mkpath(storagePath);
        s_profile->setPersistentStoragePath(storagePath);

        QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (cacheDir.isEmpty())
            cacheDir = QDir::homePath() + QStringLiteral("/.cache");
        const QString cachePath = cacheDir + QStringLiteral("/zacos9/netzac/cache");
        QDir().mkpath(cachePath);
        s_profile->setCachePath(cachePath);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        // Route all website permission requests through Netzac's Ask/Always/Never manager.
        s_profile->setPersistentPermissionsPolicy(
            QWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
#endif
        if (QWebEngineSettings *ws = s_profile->settings()) {
            ws->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
            ws->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
            ws->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, true);
            ws->setAttribute(QWebEngineSettings::PluginsEnabled, true);
            ws->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
            ws->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, true);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
            ws->setAttribute(QWebEngineSettings::BackForwardCacheEnabled, true);
#endif
            ws->setAttribute(QWebEngineSettings::AutoLoadIconsForPage, true);
            ws->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, true);
            ws->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
        }
        const NetzacPreferences initial = NetzacPreferences::load();
        const QString initialUa = initial.userAgent.trimmed().isEmpty()
            ? NetzacPreferences::defaultChromeUserAgent()
            : initial.userAgent.trimmed();
        const QString initialAcceptLang = NetzacPreferences::formatAcceptLanguageHeader(
            initial.acceptLanguages, initial.uiLanguage);
        applyBrowserIdentity(s_profile, initialUa, initialAcceptLang);
        installNetzacScripts(s_profile, initial);
    }
    return s_profile;
}

void NetzacPreferences::applyFontSettings(QWebEngineSettings *ws) const
{
    if (!ws)
        return;

    if (forceCustomFonts) {
        if (!serifFont.isEmpty())
            ws->setFontFamily(QWebEngineSettings::SerifFont, serifFont);
        else
            ws->resetFontFamily(QWebEngineSettings::SerifFont);

        if (!sansSerifFont.isEmpty())
            ws->setFontFamily(QWebEngineSettings::SansSerifFont, sansSerifFont);
        else
            ws->resetFontFamily(QWebEngineSettings::SansSerifFont);

        if (!fixedFont.isEmpty())
            ws->setFontFamily(QWebEngineSettings::FixedFont, fixedFont);
        else
            ws->resetFontFamily(QWebEngineSettings::FixedFont);

        QString stdFamily;
        if (proportionalFontStyle == ProportionalFontStyle::Serif)
            stdFamily = !serifFont.isEmpty() ? serifFont : sansSerifFont;
        else
            stdFamily = !sansSerifFont.isEmpty() ? sansSerifFont : serifFont;

        if (!stdFamily.isEmpty())
            ws->setFontFamily(QWebEngineSettings::StandardFont, stdFamily);
        else
            ws->resetFontFamily(QWebEngineSettings::StandardFont);

        const int sz = qBound(8, defaultFontSize, 36);
        ws->setFontSize(QWebEngineSettings::DefaultFontSize, sz);
        ws->setFontSize(QWebEngineSettings::DefaultFixedFontSize, qMax(8, sz - 1));
    } else {
        ws->resetFontFamily(QWebEngineSettings::StandardFont);
        ws->resetFontFamily(QWebEngineSettings::SerifFont);
        ws->resetFontFamily(QWebEngineSettings::SansSerifFont);
        ws->resetFontFamily(QWebEngineSettings::FixedFont);
        ws->resetFontSize(QWebEngineSettings::DefaultFontSize);
        ws->resetFontSize(QWebEngineSettings::DefaultFixedFontSize);
    }
}

void NetzacPreferences::apply(QWebEngineProfile *profile) const
{
    // Proxy configuration (applies process-wide for Qt/WebEngine)
    switch (proxyMode) {
    case ProxyMode::Direct:
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        break;
    case ProxyMode::System:
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        break;
    case ProxyMode::Manual: {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        const QString host = proxyHost.trimmed();
        if (host.isEmpty()) {
            QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        } else {
            const auto qtype = (proxyType == ProxyType::Socks5)
                ? QNetworkProxy::Socks5Proxy
                : QNetworkProxy::HttpProxy;
            QNetworkProxy::setApplicationProxy(QNetworkProxy(qtype, host, quint16(qBound(1, proxyPort, 65535))));
        }
        break;
    }
    }

    if (!profile)
        return;

    // Persistent ZacOS 9 storage & cache paths (ensures cookies & logins survive restarts)
    if (!profile->isOffTheRecord()) {
        QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (dataDir.isEmpty())
            dataDir = QDir::homePath() + QStringLiteral("/.local/share");
        const QString storagePath = dataDir + QStringLiteral("/zacos9/netzac/profile");
        QDir().mkpath(storagePath);
        if (profile->persistentStoragePath() != storagePath)
            profile->setPersistentStoragePath(storagePath);

        QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (cacheDir.isEmpty())
            cacheDir = QDir::homePath() + QStringLiteral("/.cache");
        const QString cachePath = cacheDir + QStringLiteral("/zacos9/netzac/cache");
        QDir().mkpath(cachePath);
        if (profile->cachePath() != cachePath)
            profile->setCachePath(cachePath);

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        profile->setPersistentPermissionsPolicy(
            QWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
#endif
    }

    // User Agent, Client Hints & Accept-Language
    const QString ua = userAgent.trimmed().isEmpty() ? defaultChromeUserAgent() : userAgent.trimmed();
    const QString acceptLangHeader = formatAcceptLanguageHeader(acceptLanguages, uiLanguage);
    applyBrowserIdentity(profile, ua, acceptLangHeader);

    // Cache & Cookies: never persist anything for off-the-record profiles
    if (profile->isOffTheRecord()) {
        profile->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
        profile->setHttpCacheMaximumSize(qBound(1, cacheMaxMb, 2048) * 1024 * 1024);
        profile->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);
    } else {
        switch (cacheMode) {
        case CacheMode::Disk:
            profile->setHttpCacheType(QWebEngineProfile::DiskHttpCache);
            break;
        case CacheMode::Memory:
            profile->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
            break;
        case CacheMode::Disabled:
            profile->setHttpCacheType(QWebEngineProfile::NoCache);
            break;
        }
        profile->setHttpCacheMaximumSize(qBound(1, cacheMaxMb, 2048) * 1024 * 1024);

        // Cookies (ForcePersistentCookies keeps session login cookies across restarts)
        if (cookiePolicy == CookiePolicy::BlockAll || sessionCookiesOnly) {
            profile->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);
        } else {
            profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
        }
    }

    const CookiePolicy policy = cookiePolicy;
    if (QWebEngineCookieStore *store = profile->cookieStore()) {
        store->setCookieFilter([policy](const QWebEngineCookieStore::FilterRequest &req) {
            switch (policy) {
            case CookiePolicy::AllowAll:
                return true;
            case CookiePolicy::BlockThirdParty:
                return !req.thirdParty;
            case CookiePolicy::BlockAll:
                return false;
            }
            return true;
        });
    }

    if (QWebEngineSettings *ws = profile->settings()) {
        ws->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
        ws->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, true);
        ws->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, !autoplayMedia);
        ws->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
        ws->setAttribute(QWebEngineSettings::PluginsEnabled, true);
        ws->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
        ws->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, true);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        ws->setAttribute(QWebEngineSettings::BackForwardCacheEnabled, true);
#endif
        ws->setAttribute(QWebEngineSettings::AutoLoadIconsForPage, true);
        ws->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, true);
        ws->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
        applyFontSettings(ws);
    }
    installNetzacScripts(profile, *this);

    NetzacAdBlocker *blocker = NetzacAdBlocker::instance();
    blocker->install(profile);
    blocker->setAcceptLanguageHeader(acceptLangHeader);
    blocker->setGoogleLoginUserAgent(googleLoginCompatUserAgentFor(ua));
    blocker->configure(adBlockEnabled, adBlockSubscriptions);
}

QString NetzacPreferences::searchUrlFor(const QString &query) const
{
    QString tmpl = QStringLiteral("https://duckduckgo.com/?q=%1");
    for (const auto &entry : searchEnginePresets()) {
        if (searchEngineId == QLatin1String(entry.id)) {
            tmpl = QString::fromLatin1(entry.value);
            break;
        }
    }
    return tmpl.arg(QString::fromUtf8(QUrl::toPercentEncoding(query)));
}

NetzacPreferences::SearchEngineForm NetzacPreferences::searchEngineForm() const
{
    QString tmpl = QStringLiteral("https://duckduckgo.com/?q=%1");
    QString id = QStringLiteral("duckduckgo");
    for (const auto &entry : searchEnginePresets()) {
        if (searchEngineId == QLatin1String(entry.id)) {
            id = QString::fromLatin1(entry.id);
            tmpl = QString::fromLatin1(entry.value);
            break;
        }
    }

    QString displayName = QStringLiteral("DuckDuckGo");
    if (id == QLatin1String("google"))
        displayName = QStringLiteral("Google");
    else if (id == QLatin1String("wiby"))
        displayName = QStringLiteral("Wiby");
    else if (id == QLatin1String("wikipedia"))
        displayName = QStringLiteral("Wikipedia");
    else if (id == QLatin1String("bing"))
        displayName = QStringLiteral("Bing");

    const int qPos = tmpl.indexOf(QLatin1Char('?'));
    const QString actionUrl = (qPos >= 0) ? tmpl.left(qPos) : tmpl;
    QString queryParam = QStringLiteral("q");
    if (qPos >= 0) {
        const QString qs = tmpl.mid(qPos + 1);
        const int eqPos = qs.indexOf(QLatin1Char('='));
        if (eqPos > 0)
            queryParam = qs.left(eqPos);
    }
    return {displayName, actionUrl, queryParam};
}

QVector<NetzacPreferences::PermissionType> NetzacPreferences::allPermissionTypes()
{
    return {
        PermissionType::Geolocation,
        PermissionType::Notifications,
        PermissionType::MediaAudioCapture,
        PermissionType::MediaVideoCapture,
        PermissionType::MediaAudioVideoCapture,
        PermissionType::ClipboardReadWrite,
        PermissionType::DesktopVideoCapture,
        PermissionType::DesktopAudioVideoCapture,
        PermissionType::MouseLock,
        PermissionType::LocalFontsAccess,
    };
}

QString NetzacPreferences::permissionTypeKey(PermissionType type)
{
    switch (type) {
    case PermissionType::Geolocation:
        return QStringLiteral("geolocation");
    case PermissionType::Notifications:
        return QStringLiteral("notifications");
    case PermissionType::MediaAudioCapture:
        return QStringLiteral("microphone");
    case PermissionType::MediaVideoCapture:
        return QStringLiteral("camera");
    case PermissionType::MediaAudioVideoCapture:
        return QStringLiteral("camera_microphone");
    case PermissionType::ClipboardReadWrite:
        return QStringLiteral("clipboard");
    case PermissionType::DesktopVideoCapture:
        return QStringLiteral("screen_capture");
    case PermissionType::DesktopAudioVideoCapture:
        return QStringLiteral("screen_audio_capture");
    case PermissionType::MouseLock:
        return QStringLiteral("mouse_lock");
    case PermissionType::LocalFontsAccess:
        return QStringLiteral("local_fonts");
    }
    return QStringLiteral("geolocation");
}

bool NetzacPreferences::permissionTypeFromKey(const QString &key, PermissionType *out)
{
    const QString clean = key.trimmed().toLower();
    for (PermissionType type : allPermissionTypes()) {
        if (permissionTypeKey(type) == clean) {
            if (out)
                *out = type;
            return true;
        }
    }
    return false;
}

QString NetzacPreferences::permissionTypeLabel(PermissionType type)
{
    switch (type) {
    case PermissionType::Geolocation:
        return ztr("Location (Geolocation)");
    case PermissionType::Notifications:
        return ztr("Notifications");
    case PermissionType::MediaAudioCapture:
        return ztr("Microphone");
    case PermissionType::MediaVideoCapture:
        return ztr("Camera");
    case PermissionType::MediaAudioVideoCapture:
        return ztr("Camera & Microphone");
    case PermissionType::ClipboardReadWrite:
        return ztr("Clipboard");
    case PermissionType::DesktopVideoCapture:
        return ztr("Screen Capture");
    case PermissionType::DesktopAudioVideoCapture:
        return ztr("Screen & Audio Capture");
    case PermissionType::MouseLock:
        return ztr("Mouse Lock");
    case PermissionType::LocalFontsAccess:
        return ztr("Local Fonts");
    }
    return ztr("Unknown");
}

QString NetzacPreferences::normalizePermissionOrigin(const QUrl &origin)
{
    if (!origin.isValid())
        return origin.toString().trimmed().toLower();
    const QString scheme = origin.scheme().trimmed().toLower();
    const QString host = origin.host().trimmed().toLower();
    if (!scheme.isEmpty() && !host.isEmpty()) {
        const int port = origin.port();
        return port >= 0
            ? QStringLiteral("%1://%2:%3").arg(scheme, host).arg(port)
            : QStringLiteral("%1://%2").arg(scheme, host);
    }
    return origin.toString(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment).trimmed();
}

NetzacPreferences::PermissionPolicy NetzacPreferences::defaultPolicyFor(PermissionType type) const
{
    return defaultPermissionPolicies.value(int(type), PermissionPolicy::Ask);
}

void NetzacPreferences::setDefaultPolicyFor(PermissionType type, PermissionPolicy policy)
{
    defaultPermissionPolicies.insert(int(type), policy);
}

NetzacPreferences::PermissionPolicy NetzacPreferences::sitePolicyFor(
    const QString &origin,
    PermissionType type,
    bool *found) const
{
    const QString clean = origin.trimmed().toLower();
    for (const SitePermissionRule &rule : sitePermissions) {
        if (rule.origin.trimmed().toLower() == clean && rule.type == type) {
            if (found)
                *found = true;
            return rule.policy;
        }
    }
    if (found)
        *found = false;
    return PermissionPolicy::Ask;
}

void NetzacPreferences::setSitePolicy(
    const QString &origin,
    PermissionType type,
    PermissionPolicy policy)
{
    const QString clean = origin.trimmed();
    if (clean.isEmpty())
        return;

    for (int i = 0; i < sitePermissions.size(); ++i) {
        if (sitePermissions.at(i).origin.compare(clean, Qt::CaseInsensitive) == 0
            && sitePermissions.at(i).type == type) {
            if (policy == PermissionPolicy::Ask) {
                sitePermissions.removeAt(i);
            } else {
                sitePermissions[i].origin = clean;
                sitePermissions[i].policy = policy;
            }
            return;
        }
    }
    if (policy != PermissionPolicy::Ask)
        sitePermissions.append({clean, type, policy});
}

QVector<NetzacPreferences::SitePermissionRule> NetzacPreferences::loadSitePermissions()
{
    QVector<SitePermissionRule> rules;
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    const int count = s.beginReadArray(QStringLiteral("permissions/sites"));
    for (int i = 0; i < count; ++i) {
        s.setArrayIndex(i);
        const QString origin = s.value(QStringLiteral("origin")).toString().trimmed();
        const QString typeKey = s.value(QStringLiteral("type")).toString();
        const int rawPolicy = s.value(QStringLiteral("policy"), int(PermissionPolicy::Ask)).toInt();
        PermissionType type = PermissionType::Geolocation;
        if (origin.isEmpty() || !permissionTypeFromKey(typeKey, &type))
            continue;
        if (rawPolicy != int(PermissionPolicy::Allow) && rawPolicy != int(PermissionPolicy::Deny))
            continue;
        const auto policy = static_cast<PermissionPolicy>(rawPolicy);

        bool updated = false;
        for (SitePermissionRule &existing : rules) {
            if (existing.origin.compare(origin, Qt::CaseInsensitive) == 0 && existing.type == type) {
                existing.origin = origin;
                existing.policy = policy;
                updated = true;
                break;
            }
        }
        if (!updated)
            rules.append({origin, type, policy});
    }
    s.endArray();
    return rules;
}

void NetzacPreferences::saveSitePermissions(const QVector<SitePermissionRule> &rules)
{
    QSettings s(QStringLiteral("zacos9"), QStringLiteral("netzac"));
    s.remove(QStringLiteral("permissions/sites"));

    QVector<SitePermissionRule> clean;
    clean.reserve(rules.size());
    for (const SitePermissionRule &rule : rules) {
        const QString origin = rule.origin.trimmed();
        if (origin.isEmpty())
            continue;
        if (rule.policy != PermissionPolicy::Allow && rule.policy != PermissionPolicy::Deny)
            continue;
        clean.append({origin, rule.type, rule.policy});
    }

    s.beginWriteArray(QStringLiteral("permissions/sites"), int(clean.size()));
    for (int i = 0; i < clean.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("origin"), clean.at(i).origin);
        s.setValue(QStringLiteral("type"), permissionTypeKey(clean.at(i).type));
        s.setValue(QStringLiteral("policy"), int(clean.at(i).policy));
    }
    s.endArray();
}

void NetzacPreferences::upsertSitePermission(
    const QString &origin,
    PermissionType type,
    PermissionPolicy policy)
{
    QVector<SitePermissionRule> rules = loadSitePermissions();
    const QString clean = origin.trimmed();
    if (clean.isEmpty())
        return;

    bool found = false;
    for (int i = 0; i < rules.size(); ++i) {
        if (rules.at(i).origin.compare(clean, Qt::CaseInsensitive) == 0
            && rules.at(i).type == type) {
            if (policy == PermissionPolicy::Ask) {
                rules.removeAt(i);
            } else {
                rules[i].origin = clean;
                rules[i].policy = policy;
            }
            found = true;
            break;
        }
    }
    if (!found && policy != PermissionPolicy::Ask)
        rules.append({clean, type, policy});
    saveSitePermissions(rules);
}

PreferencesBus *PreferencesBus::instance()
{
    static QPointer<PreferencesBus> s_bus;
    if (!s_bus)
        s_bus = new PreferencesBus(QCoreApplication::instance());
    return s_bus.data();
}

PreferencesBus::PreferencesBus(QObject *parent)
    : QObject(parent)
    , m_instanceId(QUuid::createUuid().toString(QUuid::Id128))
{
    QString configRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (configRoot.isEmpty())
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    m_syncDir = configRoot + QStringLiteral("/zacos9");
    m_syncFilePath = m_syncDir + QStringLiteral("/netzac-sync.rev");

    QFile existing(m_syncFilePath);
    if (existing.open(QIODevice::ReadOnly | QIODevice::Text))
        m_lastToken = QString::fromUtf8(existing.readAll()).trimmed();

    m_reloadTimer = new QTimer(this);
    m_reloadTimer->setSingleShot(true);
    m_reloadTimer->setInterval(50);
    connect(m_reloadTimer, &QTimer::timeout, this, &PreferencesBus::handleExternalSync);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        if (m_reloadTimer)
            m_reloadTimer->start();
    });
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        if (m_reloadTimer)
            m_reloadTimer->start();
    });
    ensureWatcher();
}

void PreferencesBus::ensureWatcher()
{
    if (!m_watcher)
        return;
    if (!m_syncDir.isEmpty()) {
        QDir().mkpath(m_syncDir);
        if (QFileInfo::exists(m_syncDir) && !m_watcher->directories().contains(m_syncDir))
            m_watcher->addPath(m_syncDir);
    }
    if (!m_syncFilePath.isEmpty()
        && QFileInfo::exists(m_syncFilePath)
        && !m_watcher->files().contains(m_syncFilePath)) {
        m_watcher->addPath(m_syncFilePath);
    }
}

void PreferencesBus::writeSyncToken(bool resetAll)
{
    QDir().mkpath(m_syncDir);
    const QString token = QStringLiteral("%1:%2:%3")
        .arg(m_instanceId)
        .arg(++m_localSeq)
        .arg(resetAll ? 1 : 0);
    QFile f(m_syncFilePath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        f.write(token.toUtf8());
        f.close();
        m_lastToken = token;
    }
    ensureWatcher();
}

void PreferencesBus::broadcast(const NetzacPreferences &prefs, bool resetAll)
{
    writeSyncToken(resetAll);
    emit preferencesChanged(prefs, resetAll);
}

void PreferencesBus::handleExternalSync()
{
    ensureWatcher();
    QFile f(m_syncFilePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QString token = QString::fromUtf8(f.readAll()).trimmed();
    if (token.isEmpty() || token == m_lastToken || token.startsWith(m_instanceId + QLatin1Char(':')))
        return;

    m_lastToken = token;
    const bool remoteResetAll = token.endsWith(QStringLiteral(":1"));
    const NetzacPreferences loaded = NetzacPreferences::load();
    loaded.apply(netzacProfile());
    if (auto *app = qobject_cast<QApplication *>(QApplication::instance())) {
        if (loaded.uiTheme != activeUiTheme()
            || loaded.uiFontMode != activeUiFontMode()
            || remoteResetAll) {
            setUiFontMode(loaded.uiFontMode);
            applyZacos9Theme(*app, loaded.uiTheme);
        }
    }
    emit preferencesChanged(loaded, remoteResetAll);
}

std::shared_ptr<QWebEngineProfile> createPrivateNetzacProfile()
{
    std::shared_ptr<QWebEngineProfile> profile(
        new QWebEngineProfile(),
        [](QWebEngineProfile *p) {
            if (p)
                p->deleteLater();
        });
    profile->installUrlSchemeHandler(
        QByteArrayLiteral("netzac-asset"), new NetzacAssetSchemeHandler(profile.get()));
    NetzacPreferences::load().apply(profile.get());
    return profile;
}
