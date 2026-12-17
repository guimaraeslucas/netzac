#pragma once

#include "preferences.h"
#include "updater.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVector>

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
#include <QWebEngineWebAuthUxRequest>
#endif

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QSslSocket;
class QStackedWidget;
class QTableWidget;
class QWebEngineDownloadRequest;

class AccentSwatchWidget;
class DownloadGlobeWidget;
class PlatinumPopupButton;
class PlatinumProgressBar;

QPushButton *makeDialogButton(const QString &text, bool isDefault = false, QWidget *parent = nullptr);
QString platinumOpenFileName(
    QWidget *parent,
    const QString &caption,
    const QString &dir = QString(),
    const QString &filter = QString());
QString platinumSaveFileName(
    QWidget *parent,
    const QString &caption,
    const QString &dirOrFile = QString(),
    const QString &filter = QString());

class PlatinumDialog : public QDialog {
    Q_OBJECT

public:
    explicit PlatinumDialog(QWidget *parent = nullptr);
};

class PlatinumAlertDialog : public PlatinumDialog {
    Q_OBJECT

public:
    PlatinumAlertDialog(
        const QString &title,
        const QString &message,
        const QString &kind = QStringLiteral("info"),
        QWidget *parent = nullptr);
};

class AboutDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget *parent = nullptr);
};

class BookmarksDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit BookmarksDialog(
        QVector<QPair<QString, QString>> *bookmarks,
        const QVector<NetzacPreferences::PersonalToolbarItem> &personalToolbar = {},
        QWidget *parent = nullptr);

signals:
    void openRequested(const QString &url);
    void bookmarksModified();

private slots:
    void openSelected();
    void deleteSelected();
    void importBookmarks();
    void exportBookmarks();

private:
    void refresh();

    QVector<QPair<QString, QString>> *m_bookmarks = nullptr;
    QVector<NetzacPreferences::PersonalToolbarItem> m_personalToolbar;
    QListWidget *m_list = nullptr;
};

class PreferencesDialog : public PlatinumDialog {
    Q_OBJECT

public:
    static constexpr int kCategorySitesSidebar = 5;
    static constexpr int kCategoryTerminal = 13;

    PreferencesDialog(
        const NetzacPreferences &prefs,
        const QString &currentUrl = QString(),
        QWidget *parent = nullptr);

    NetzacPreferences preferences() const;
    bool didResetAll() const { return m_resetRequested; }
    bool shouldRestartTerminals() const;
    void selectCategory(int index);

protected:
    void changeEvent(QEvent *event) override;

private:
    void refreshDefaultBrowserStatus();
    QWidget *buildNavigatorPage(const QString &currentUrl);
    QWidget *buildAppearancePage();
    QWidget *buildLanguagesPage();
    QWidget *buildCalmModePage();
    QWidget *buildPersonalToolbarPage();
    QWidget *buildSitesSidebarPage(const QString &currentUrl);
    QWidget *buildQuickLinksPage();
    QWidget *buildCookiesPage();
    QWidget *buildPermissionsPage();
    QWidget *buildCachePage();
    QWidget *buildProxiesPage();
    QWidget *buildUserAgentPage();
    QWidget *buildAdBlockerPage();
    QWidget *buildTerminalPage();
    void updateProxyControlsEnabled();
    void refreshAdBlockList();
    void addAdBlockListUrl();
    void updateAdBlockStatus();
    void refreshSitePermissionsTable();
    void updateSitePermissionButtons();

    NetzacPreferences m_prefs;
    QListWidget *m_categoryList = nullptr;
    QLabel *m_pageHeader = nullptr;
    QStackedWidget *m_stack = nullptr;

    // Navigator
    QLineEdit *m_homeEdit = nullptr;
    PlatinumPopupButton *m_startupPopup = nullptr;
    PlatinumPopupButton *m_searchPopup = nullptr;
    QCheckBox *m_imagesChk = nullptr;
    QCheckBox *m_jsChk = nullptr;
    QCheckBox *m_rememberPasswordsChk = nullptr;
    QCheckBox *m_disableGpuChk = nullptr;
    QCheckBox *m_energySaverChk = nullptr;
    QLabel *m_defaultBrowserLbl = nullptr;
    QPushButton *m_setDefaultBrowserBtn = nullptr;
    bool m_resetRequested = false;

    // Appearance
    PlatinumPopupButton *m_uiThemePopup = nullptr;
    PlatinumPopupButton *m_uiFontPopup = nullptr;
    QCheckBox *m_scrollbarsChk = nullptr;
    QLabel *m_scrollbarAccentLbl = nullptr;
    PlatinumPopupButton *m_scrollbarAccentPopup = nullptr;
    AccentSwatchWidget *m_accentSwatch = nullptr;
    QCheckBox *m_forceFontsChk = nullptr;
    QWidget *m_fontsBox = nullptr;
    PlatinumPopupButton *m_fontStylePopup = nullptr;
    QComboBox *m_serifFontCombo = nullptr;
    QComboBox *m_sansFontCombo = nullptr;
    QComboBox *m_fixedFontCombo = nullptr;
    QSpinBox *m_fontSizeSpin = nullptr;

    // Calm Mode
    PlatinumPopupButton *m_calmJsPopup = nullptr;
    QRadioButton *m_calmLayoutClean = nullptr;
    QRadioButton *m_calmLayoutReader = nullptr;
    QCheckBox *m_calmRemoveScriptsChk = nullptr;
    QCheckBox *m_calmRemoveIframesChk = nullptr;
    QCheckBox *m_calmRemoveVideosChk = nullptr;
    QCheckBox *m_calmRemoveAdsChk = nullptr;
    QCheckBox *m_calmNormalizeTablesChk = nullptr;
    QSpinBox *m_calmMaxImgSpin = nullptr;
    QLineEdit *m_calmExcludedHostsEdit = nullptr;

    // Personal Toolbar
    QVector<NetzacPreferences::PersonalToolbarItem> m_personalItems;
    QListWidget *m_ptList = nullptr;

    // Sites Sidebar
    QCheckBox *m_showSitesSidebarChk = nullptr;
    QVector<NetzacPreferences::SitesSidebarItem> m_sitesSidebarDraft;
    QListWidget *m_sitesSidebarList = nullptr;

    // Quick Links (Mail / Chat / Git)
    QLineEdit *m_mailUrlEdit = nullptr;
    QLineEdit *m_chatUrlEdit = nullptr;
    QLineEdit *m_gitUrlEdit = nullptr;

    // Cookies
    QRadioButton *m_cookieAllowAll = nullptr;
    QRadioButton *m_cookieBlockThird = nullptr;
    QRadioButton *m_cookieBlockAll = nullptr;
    QCheckBox *m_cookieSessionChk = nullptr;
    QLabel *m_cookieStatusLbl = nullptr;

    // Permissions
    QCheckBox *m_autoplayMediaChk = nullptr;
    QTableWidget *m_defaultPermTable = nullptr;
    QVector<PlatinumPopupButton *> m_defaultPermPopups;
    QVector<NetzacPreferences::SitePermissionRule> m_sitePermissions;
    QTableWidget *m_sitePermTable = nullptr;
    QPushButton *m_permAllowBtn = nullptr;
    QPushButton *m_permDenyBtn = nullptr;
    QPushButton *m_permRemoveBtn = nullptr;
    QPushButton *m_permClearBtn = nullptr;

    // Cache
    PlatinumPopupButton *m_cachePopup = nullptr;
    QSpinBox *m_cacheMaxSpin = nullptr;
    QLabel *m_cacheStatusLbl = nullptr;

    // Proxies
    QRadioButton *m_proxyDirect = nullptr;
    QRadioButton *m_proxySystem = nullptr;
    QRadioButton *m_proxyManual = nullptr;
    QWidget *m_proxyManualBox = nullptr;
    PlatinumPopupButton *m_proxyTypePopup = nullptr;
    QLineEdit *m_proxyHostEdit = nullptr;
    QSpinBox *m_proxyPortSpin = nullptr;

    // Languages
    PlatinumPopupButton *m_uiLangPopup = nullptr;
    QListWidget *m_acceptLangList = nullptr;
    PlatinumPopupButton *m_addLangPopup = nullptr;
    QPushButton *m_langUpBtn = nullptr;
    QPushButton *m_langDownBtn = nullptr;
    QPushButton *m_langRemoveBtn = nullptr;
    QLabel *m_acceptLangHeaderLbl = nullptr;

    // User Agent
    PlatinumPopupButton *m_uaPresetPopup = nullptr;
    QLineEdit *m_uaEdit = nullptr;
    bool m_syncingUa = false;
    bool m_uaUserSelected = false;

    // Ad Blocker
    QStringList m_adBlockUrls;
    QCheckBox *m_adBlockChk = nullptr;
    QListWidget *m_adBlockList = nullptr;
    QLabel *m_adBlockStatusLbl = nullptr;
    QPushButton *m_adBlockAddBtn = nullptr;
    QPushButton *m_adBlockRemoveBtn = nullptr;
    QPushButton *m_adBlockDefaultsBtn = nullptr;
    QPushButton *m_adBlockUpdateBtn = nullptr;

    // Terminal
    QLineEdit *m_termExecEdit = nullptr;
    QLineEdit *m_termFlagsEdit = nullptr;
    QComboBox *m_termFontCombo = nullptr;
    QSpinBox *m_termFontSizeSpin = nullptr;
    QCheckBox *m_termRestartOnApplyChk = nullptr;
};

class DownloadDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit DownloadDialog(QWebEngineDownloadRequest *download, QWidget *parent = nullptr);
    ~DownloadDialog() override;

public slots:
    void reject() override;

private slots:
    void browseDestination();
    void startDownload();
    void updateProgress();
    void openDownloadedFile();
    void openContainingFolder();

private:
    QString resolvedTargetPath() const;
    void finalizeIfReady();
    void finishDownloadUi(bool success, const QString &errorText = QString());

    QPointer<QWebEngineDownloadRequest> m_download;
    QTemporaryDir m_stagingDir;
    QString m_stagingPath;
    QString m_suggestedName;
    QString m_targetPath;
    bool m_userConfirmed = false;
    bool m_downloadDone = false;
    bool m_downloadSuccess = false;
    QString m_downloadError;
    bool m_finished = false;
    bool m_openAutoToggled = false;
    bool m_userToggledOpen = false;

    QElapsedTimer m_elapsed;
    QTimer m_tickTimer;

    DownloadGlobeWidget *m_globeAnim = nullptr;
    QLabel *m_fileNameLbl = nullptr;
    QLabel *m_sourceUrlLbl = nullptr;
    QLabel *m_sizeInfoLbl = nullptr;

    QWidget *m_promptBox = nullptr;
    QRadioButton *m_saveCustomRadio = nullptr;
    QRadioButton *m_saveTempRadio = nullptr;
    QLineEdit *m_customPathEdit = nullptr;
    QPushButton *m_browseBtn = nullptr;
    QLabel *m_tempPathLbl = nullptr;

    QWidget *m_progressBox = nullptr;
    QLabel *m_savingToLbl = nullptr;
    PlatinumProgressBar *m_progressBar = nullptr;
    QLabel *m_downloadedLbl = nullptr;
    QLabel *m_rateLbl = nullptr;
    QLabel *m_elapsedLbl = nullptr;
    QLabel *m_remainingLbl = nullptr;

    QCheckBox *m_openAfterChk = nullptr;

    QPushButton *m_startBtn = nullptr;
    QPushButton *m_openFileBtn = nullptr;
    QPushButton *m_openFolderBtn = nullptr;
    QPushButton *m_cancelCloseBtn = nullptr;
};

class CertificateInfoDialog : public PlatinumDialog {
    Q_OBJECT

public:
    CertificateInfoDialog(const QString &title, const QString &url, QWidget *parent = nullptr);
    ~CertificateInfoDialog() override;

signals:
    void inspectRequested();

private:
    void startCertificateLookup(const QUrl &url);
    void displayCertificateResult();
    void finishLookupWithError(const QString &reason);

    QPlainTextEdit *m_detailsEdit = nullptr;
    QPushButton *m_copyBtn = nullptr;
    QPointer<QSslSocket> m_socket;
    QTimer m_timeoutTimer;
    QStringList m_sslWarnings;
    bool m_lookupFinished = false;
    QString m_host;
    quint16 m_port = 443;
};

class PermissionPromptDialog : public PlatinumDialog {
    Q_OBJECT

public:
    enum class Decision {
        Dismissed = 0,
        Never,
        JustNow,
        Always,
    };

    PermissionPromptDialog(
        const QUrl &origin,
        NetzacPreferences::PermissionType permissionType,
        QWidget *parent = nullptr);

signals:
    void decided(PermissionPromptDialog::Decision decision);

private:
    Decision m_decision = Decision::Dismissed;
};

class PageSourceDialog : public PlatinumDialog {
    Q_OBJECT

public:
    PageSourceDialog(
        const QString &title,
        const QString &url,
        const QString &sourceHtml,
        QWidget *parent = nullptr);

signals:
    void sourceSaved(const QString &path);

private:
    QString m_sourceHtml;
    QPlainTextEdit *m_sourceEdit = nullptr;
    QPushButton *m_copySelBtn = nullptr;
    QPushButton *m_copyAllBtn = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QLabel *m_feedbackLbl = nullptr;
};

class WhatsNewDialog : public PlatinumDialog {
    Q_OBJECT

public:
    WhatsNewDialog(
        const QString &version,
        const QString &notesText,
        QWidget *parent = nullptr);

    bool dontShowAgain() const;

private:
    QCheckBox *m_dontShowChk = nullptr;
};

class WelcomeThemeDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit WelcomeThemeDialog(
        NetzacPreferences::UiTheme initialTheme,
        bool systemPrefersDark = false,
        QWidget *parent = nullptr);

    NetzacPreferences::UiTheme selectedTheme() const;

public slots:
    void reject() override;

private:
    void updateSelectionUi(bool previewTheme);

    NetzacPreferences::UiTheme m_initialTheme;
    NetzacPreferences::UiTheme m_zacos9Theme;
    QRadioButton *m_zacos9Radio = nullptr;
    QRadioButton *m_systemRadio = nullptr;
    QRadioButton *m_systemLightRadio = nullptr;
    QRadioButton *m_systemDarkRadio = nullptr;
    QWidget *m_zacos9Panel = nullptr;
    QWidget *m_systemPanel = nullptr;
};

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
class WebAuthDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit WebAuthDialog(QWebEngineWebAuthUxRequest *request, QWidget *parent = nullptr);

    bool shouldShowInitially() const { return m_showOnCurrentState; }

public slots:
    void reject() override;

private:
    void updateForState(QWebEngineWebAuthUxRequest::WebAuthUxState state);
    void onConfirmClicked();
    void onRetryClicked();

    QPointer<QWebEngineWebAuthUxRequest> m_request;
    bool m_terminal = false;
    bool m_showOnCurrentState = false;
    QLabel *m_iconLbl = nullptr;
    QLabel *m_headingLbl = nullptr;
    QLabel *m_descLbl = nullptr;
    QListWidget *m_accountList = nullptr;
    QWidget *m_pinBox = nullptr;
    QLineEdit *m_pinEdit = nullptr;
    QLabel *m_confirmPinLbl = nullptr;
    QLineEdit *m_confirmPinEdit = nullptr;
    QLabel *m_pinErrorLbl = nullptr;
    QPushButton *m_okBtn = nullptr;
    QPushButton *m_retryBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};
#endif

class UpdateAvailableDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit UpdateAvailableDialog(const UpdateInfo &info, QWidget *parent = nullptr);
};

class UpdateDownloadDialog : public PlatinumDialog {
    Q_OBJECT

public:
    UpdateDownloadDialog(UpdateManager *manager, const UpdateInfo &info, QWidget *parent = nullptr);

public slots:
    void reject() override;

private:
    void onProgress(qint64 received, qint64 total);
    void onDownloadFinished(const QString &filePath);
    void onDownloadFailed(const QString &error);
    void onInstallClicked();

    UpdateManager *m_manager = nullptr;
    QLabel *m_statusLbl = nullptr;
    PlatinumProgressBar *m_progressBar = nullptr;
    QLabel *m_bytesLbl = nullptr;
    QPushButton *m_installBtn = nullptr;
    QPushButton *m_cancelCloseBtn = nullptr;
    QString m_downloadedFile;
    bool m_readyToInstall = false;
    bool m_finished = false;
};

class ClearBrowsingDataDialog : public PlatinumDialog {
    Q_OBJECT

public:
    explicit ClearBrowsingDataDialog(QWidget *parent = nullptr);

    ClearBrowsingDataOptions options() const;

private slots:
    void updateClearButtonState();

private:
    QCheckBox *m_historyChk = nullptr;
    QCheckBox *m_cookiesChk = nullptr;
    QCheckBox *m_downloadsChk = nullptr;
    QCheckBox *m_cacheChk = nullptr;
    QCheckBox *m_passwordsChk = nullptr;
    QCheckBox *m_permissionsChk = nullptr;
    QPushButton *m_clearBtn = nullptr;
};
