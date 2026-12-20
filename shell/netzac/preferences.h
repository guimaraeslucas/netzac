#pragma once

#include "calmmode.h"
#include "terminalconfig.h"

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <memory>

class QFileSystemWatcher;
class QTimer;
class QWebEngineProfile;
class QWebEngineSettings;

struct ClearBrowsingDataOptions {
    bool clearBrowsingHistory = true;
    bool clearCookies = true;
    bool clearDownloadHistory = false;
    bool clearCache = false;
    bool clearPasswords = false;
    bool clearSitePermissions = false;

    bool anySelected() const
    {
        return clearBrowsingHistory
            || clearCookies
            || clearDownloadHistory
            || clearCache
            || clearPasswords
            || clearSitePermissions;
    }
};

struct NetzacPreferences {
    enum class CookiePolicy {
        AllowAll = 0,
        BlockThirdParty = 1,
        BlockAll = 2,
    };

    enum class CacheMode {
        Disk = 0,
        Memory = 1,
        Disabled = 2,
    };

    enum class ProxyMode {
        Direct = 0,
        System = 1,
        Manual = 2,
    };

    enum class ProxyType {
        Http = 0,
        Socks5 = 1,
    };

    enum class StartupMode {
        HomePage = 0,
        RestoreLastPage = 1,
    };

    enum class LinkOpenMode {
        Tabs = 0,
        Windows = 1,
    };

    enum class TabBarStyle {
        IE45Left = 0,
        ChromeTop = 1,
    };

    enum class ProportionalFontStyle {
        SansSerif = 0,
        Serif = 1,
    };

    enum class UiTheme {
        Platinum = 0,
        Light = 1,
        Dark = 2,
        Zacos9 = 3,
    };

    enum class UiFontMode {
        NetzacDefault = 0,
        BundledZacos9 = 1,
        BundledCloecoal = 2,
        SystemFont = 3,
    };

    enum class PermissionType {
        Geolocation = 0,
        Notifications = 1,
        MediaAudioCapture = 2,
        MediaVideoCapture = 3,
        MediaAudioVideoCapture = 4,
        ClipboardReadWrite = 5,
        DesktopVideoCapture = 6,
        DesktopAudioVideoCapture = 7,
        MouseLock = 8,
        LocalFontsAccess = 9,
    };

    enum class PermissionPolicy {
        Ask = 0,
        Allow = 1,
        Deny = 2,
    };

    struct SitePermissionRule {
        QString origin;
        PermissionType type = PermissionType::Geolocation;
        PermissionPolicy policy = PermissionPolicy::Allow;
    };

    struct AccentEntry {
        const char *id;
        QString label;
        const char *swatchHex;
    };

    struct PresetEntry {
        const char *id;
        QString label;
        const char *value;
    };

    struct PersonalToolbarSubItem {
        QString title;
        QString url;
    };

    struct PersonalToolbarItem {
        QString title;
        QString url;
        QString icon;
        bool isFolder = false;
        QVector<PersonalToolbarSubItem> children;
    };

    struct SitesSidebarItem {
        QString title;
        QString url;
    };

    QString homeUrl;
    StartupMode startupMode = StartupMode::HomePage;
    LinkOpenMode linkOpenMode = LinkOpenMode::Tabs;
    TabBarStyle tabBarStyle = TabBarStyle::IE45Left;
    bool leftTabsCollapsed = false;
    bool defaultBrowserPrompted = false;
    bool welcomeShown = false;
    QString lastSeenWhatsNewVersion;
    bool whatsNewSuppressed = false;
    QString lastUrl;
    QStringList lastTabs;
    int lastActiveTab = 0;
    QString searchEngineId;
    bool autoloadImages = true;
    bool enableJavaScript = true;
    bool rememberPasswords = true;
    bool showNavButtonText = true;
    bool showNavToolbar = true;
    bool showLocationToolbar = true;
    bool showPersonalToolbar = true;
    bool showStatusBar = true;
    bool disableGpuAcceleration = false;
    bool energySaverMode = false;
    bool devToolsDetached = false;
    bool enablePlatinumScrollbars = true;
    QString scrollbarAccent;
    UiTheme uiTheme = UiTheme::Platinum;
    bool uiThemePrompted = false;
    UiFontMode uiFontMode = UiFontMode::NetzacDefault;
    bool forceCustomFonts = false;
    ProportionalFontStyle proportionalFontStyle = ProportionalFontStyle::SansSerif;
    QString serifFont;
    QString sansSerifFont;
    QString fixedFont;
    int defaultFontSize = 16;
    CalmConfig calm;
    TerminalSettings terminal;

    QVector<PersonalToolbarItem> personalToolbar;
    bool showSitesSidebar = true;
    bool sitesSidebarTerminalSeeded = false;
    QVector<SitesSidebarItem> sitesSidebarItems;
    QString mailUrl;
    QString chatUrl;
    QString gitUrl;

    CookiePolicy cookiePolicy = CookiePolicy::AllowAll;
    bool sessionCookiesOnly = false;

    CacheMode cacheMode = CacheMode::Disk;
    int cacheMaxMb = 50;

    ProxyMode proxyMode = ProxyMode::System;
    ProxyType proxyType = ProxyType::Http;
    QString proxyHost;
    int proxyPort = 8080;

    QString userAgentPreset;
    QString userAgent;
    bool userAgentUserSelected = false;

    QString uiLanguage;
    QStringList acceptLanguages;

    bool adBlockEnabled = false;
    QStringList adBlockSubscriptions;

    bool autoplayMedia = false;
    QMap<int, PermissionPolicy> defaultPermissionPolicies;
    QVector<SitePermissionRule> sitePermissions;

    static NetzacPreferences defaults();
    static NetzacPreferences load();
    static bool isGpuAccelerationDisabled();
    static void resetAll();
    static void clearBrowsingData(
        const ClearBrowsingDataOptions &options,
        QWebEngineProfile *extraProfile = nullptr);
    static void applyPendingProfileCleanup();
    void save() const;
    static void saveLastUrl(const QString &url);
    static void saveLastTabs(const QStringList &urls, int activeIndex);
    static void ensureDesktopEntryRegistered();
    static bool isDefaultBrowser();
    static bool setAsDefaultBrowser();
    struct SearchEngineForm {
        QString displayName;
        QString actionUrl;
        QString queryParam;
    };

    void apply(QWebEngineProfile *profile) const;
    void applyFontSettings(QWebEngineSettings *settings) const;
    QString searchUrlFor(const QString &query) const;
    SearchEngineForm searchEngineForm() const;

    static QVector<PresetEntry> searchEnginePresets();
    static QVector<PresetEntry> userAgentPresets();
    static QVector<AccentEntry> scrollbarAccentPresets();
    static QStringList defaultAdBlockSubscriptions();
    static QVector<PersonalToolbarItem> defaultPersonalToolbar();
    static QVector<SitesSidebarItem> defaultSitesSidebarItems();
    static QString defaultChromeUserAgent();
    static QString defaultUserAgentPresetId();
    static QString userAgentForPreset(const QString &presetId);
    static QString configuredUiLanguage();
    static QVector<PresetEntry> uiLanguagePresets();
    static QVector<PresetEntry> webLanguageChoices();
    static QStringList effectiveAcceptLanguages(
        const QStringList &languages,
        const QString &uiLanguage = QString());
    static QString formatAcceptLanguageHeader(
        const QStringList &languages,
        const QString &uiLanguage = QString());

    static QVector<PermissionType> allPermissionTypes();
    static QString permissionTypeKey(PermissionType type);
    static bool permissionTypeFromKey(const QString &key, PermissionType *out);
    static QString permissionTypeLabel(PermissionType type);
    static QString normalizePermissionOrigin(const QUrl &origin);

    PermissionPolicy defaultPolicyFor(PermissionType type) const;
    void setDefaultPolicyFor(PermissionType type, PermissionPolicy policy);
    PermissionPolicy sitePolicyFor(const QString &origin, PermissionType type, bool *found = nullptr) const;
    void setSitePolicy(const QString &origin, PermissionType type, PermissionPolicy policy);

    static QVector<SitePermissionRule> loadSitePermissions();
    static void saveSitePermissions(const QVector<SitePermissionRule> &rules);
    static void upsertSitePermission(const QString &origin, PermissionType type, PermissionPolicy policy);
};

class PasswordStorage {
public:
    struct Credential {
        QString username;
        QString password;
    };

    static bool isAvailable();
    static bool saveCredential(const QString &host, const QString &username, const QString &password);
    static QVector<Credential> lookupCredentials(const QString &host);
    static bool lookupCredential(const QString &host, Credential *out);
    static void clearAll();
};

QWebEngineProfile *netzacProfile();
std::shared_ptr<QWebEngineProfile> createPrivateNetzacProfile();

class PreferencesBus : public QObject {
    Q_OBJECT

public:
    static PreferencesBus *instance();

    void broadcast(const NetzacPreferences &prefs, bool resetAll = false);

signals:
    void preferencesChanged(const NetzacPreferences &prefs, bool resetAll);

private:
    explicit PreferencesBus(QObject *parent = nullptr);
    void ensureWatcher();
    void writeSyncToken(bool resetAll);
    void handleExternalSync();

    QString m_instanceId;
    quint64 m_localSeq = 0;
    QString m_lastToken;
    QString m_syncDir;
    QString m_syncFilePath;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_reloadTimer = nullptr;
};
