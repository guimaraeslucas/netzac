#include "netzacwindow.h"

#include "bookmarks.h"
#include "dialogs.h"
#include "hibernation.h"
#include "i18n.h"
#include "platinum.h"
#include "webview.h"
#include "widgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QColor>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QHostAddress>
#include <QHBoxLayout>
#include <QHoverEvent>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOptionButton>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEngineContextMenuRequest>
#include <QWebEngineHistory>
#include <QWebEngineLoadingInfo>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineSettings>
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
#include <QWebEngineWebAuthUxRequest>
#endif

#include <functional>
#include <memory>
#include <utility>

namespace
{

    bool isInsideWebEngineView(const QWidget *widget)
    {
        for (const QWidget *w = widget; w; w = w->parentWidget())
        {
            if (qobject_cast<const QWebEngineView *>(w) != nullptr)
                return true;
        }
        return false;
    }

    QStringList candidateHtmlLangs()
    {
        const QString configured = NetzacPreferences::configuredUiLanguage();
        if (configured == QLatin1String("en"))
            return {QStringLiteral("en")};

        QStringList rawTags;
        if (!configured.isEmpty())
        {
            rawTags.append(configured);
        }
        else
        {
#if !defined(Q_OS_WIN)
            const QByteArray langEnv = qgetenv("LANGUAGE");
            if (!langEnv.isEmpty())
            {
                for (const QByteArray &part : langEnv.split(':'))
                {
                    const QString tag = QString::fromUtf8(part).trimmed();
                    if (!tag.isEmpty())
                        rawTags.append(tag);
                }
            }
            for (const char *var : {"LC_ALL", "LC_MESSAGES", "LANG"})
            {
                const QString val = qEnvironmentVariable(var).trimmed();
                if (!val.isEmpty() && val != QLatin1String("C") && val != QLatin1String("POSIX"))
                {
                    QString cleaned = val.section(QLatin1Char('.'), 0, 0).section(QLatin1Char('@'), 0, 0);
                    if (!cleaned.isEmpty() && cleaned != QLatin1String("C") && cleaned != QLatin1String("POSIX"))
                        rawTags.append(cleaned);
                }
            }
#endif
            const QLocale sys = QLocale::system();
            rawTags.append(sys.uiLanguages());
            rawTags.append(sys.name());
            rawTags.append(QLocale(sys.language(), QLocale::AnyCountry).name());
        }

        QStringList out;
        auto addUnique = [&out](const QString &t)
        {
            if (!t.isEmpty() && !out.contains(t))
                out.append(t);
        };

        for (QString tag : rawTags)
        {
            tag.replace(QLatin1Char('-'), QLatin1Char('_'));
            tag = tag.trimmed();
            if (tag.isEmpty() || tag == QLatin1String("C") || tag == QLatin1String("POSIX"))
                continue;
            addUnique(tag);
            const int sep = tag.indexOf(QLatin1Char('_'));
            const QString base = (sep > 0) ? tag.left(sep) : tag;
            addUnique(base);
            if (base == QLatin1String("fr"))
                addUnique(QStringLiteral("fr_FR"));
            else if (base == QLatin1String("zh"))
                addUnique(QStringLiteral("zh_CN"));
        }
        addUnique(QStringLiteral("en"));
        return out;
    }

    QString loadLocalizedHtmlResource(const QString &filename)
    {
        for (const QString &lang : candidateHtmlLangs())
        {
            QFile file(QStringLiteral(":/netzac/html/%1/%2").arg(lang, filename));
            if (file.open(QIODevice::ReadOnly | QIODevice::Text))
                return QString::fromUtf8(file.readAll());
        }
        return QString();
    }

    QString readResourceText(const QString &resPath)
    {
        QFile f(resPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString::fromUtf8(f.readAll());
        return QString();
    }

    const QIcon &builtinFaviconIcon()
    {
        static const QIcon icon(QStringLiteral(":/netzac/html/global/favicon.ico"));
        return icon;
    }

    QString inlinedJetBrainsMonoCss()
    {
        static const QString cached = []()
        {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            QString css = readResourceText(QStringLiteral(":/netzac/html/global/jetbrainsmono.css"));
            static const char *kWoff2Files[] = {
                "JetBrainsMono-Thin.woff2",
                "JetBrainsMono-ThinItalic.woff2",
                "JetBrainsMono-ExtraLight.woff2",
                "JetBrainsMono-ExtraLightItalic.woff2",
                "JetBrainsMono-Light.woff2",
                "JetBrainsMono-LightItalic.woff2",
                "JetBrainsMono-Regular.woff2",
                "JetBrainsMono-Italic.woff2",
                "JetBrainsMono-Medium.woff2",
                "JetBrainsMono-MediumItalic.woff2",
                "JetBrainsMono-SemiBold.woff2",
                "JetBrainsMono-SemiBoldItalic.woff2",
                "JetBrainsMono-Bold.woff2",
                "JetBrainsMono-BoldItalic.woff2",
                "JetBrainsMono-ExtraBold.woff2",
                "JetBrainsMono-ExtraBoldItalic.woff2",
            };
            for (const char *name : kWoff2Files)
            {
                const QString fileName = QString::fromLatin1(name);
                css.replace(fileName, QStringLiteral("netzac-asset://global/") + fileName);
            }
            return css;
#else
            struct FallbackWeight
            {
                int weight;
                const char *file;
            };
            static constexpr FallbackWeight kCoreWeights[] = {
                {400, "JetBrainsMono-Regular.woff2"},
                {500, "JetBrainsMono-Medium.woff2"},
                {600, "JetBrainsMono-SemiBold.woff2"},
                {700, "JetBrainsMono-Bold.woff2"},
            };
            QString css;
            for (const auto &entry : kCoreWeights)
            {
                QFile wf(QStringLiteral(":/netzac/html/global/") + QString::fromLatin1(entry.file));
                if (!wf.open(QIODevice::ReadOnly))
                    continue;
                const QString dataUri = QStringLiteral("data:font/woff2;base64,") + QString::fromLatin1(wf.readAll().toBase64());
                css += QStringLiteral(
                           "@font-face {\n"
                           "  font-family: 'JetBrains Mono';\n"
                           "  font-style: normal;\n"
                           "  font-weight: %1;\n"
                           "  font-display: swap;\n"
                           "  src: url('%2') format('woff2');\n"
                           "}\n")
                           .arg(entry.weight)
                           .arg(dataUri);
            }
            return css;
#endif
        }();
        return cached;
    }

    QString inlinedCloecoalCss()
    {
        static const QString cached = []()
        {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            QString css = readResourceText(QStringLiteral(":/netzac/html/global/cloecoal.css"));
            static const char *kFontFiles[] = {
                "Cloecoal-Regular.woff2",
                "Cloecoal-Regular.ttf",
                "Cloecoal-Italic.woff2",
                "Cloecoal-Italic.ttf",
            };
            for (const char *name : kFontFiles)
            {
                const QString fileName = QString::fromLatin1(name);
                css.replace(fileName, QStringLiteral("netzac-asset://global/") + fileName);
            }
            return css;
#else
            struct FallbackFace
            {
                const char *style;
                const char *file;
            };
            static constexpr FallbackFace kFaces[] = {
                {"normal", "Cloecoal-Regular.woff2"},
                {"italic", "Cloecoal-Italic.woff2"},
            };
            QString css;
            for (const auto &entry : kFaces)
            {
                QFile wf(QStringLiteral(":/netzac/html/global/") + QString::fromLatin1(entry.file));
                if (!wf.open(QIODevice::ReadOnly))
                    continue;
                const QString dataUri = QStringLiteral("data:font/woff2;base64,") + QString::fromLatin1(wf.readAll().toBase64());
                css += QStringLiteral(
                           "@font-face {\n"
                           "  font-family: 'Cloecoal';\n"
                           "  font-style: %1;\n"
                           "  font-display: swap;\n"
                           "  src: url('%2') format('woff2');\n"
                           "}\n")
                           .arg(QString::fromLatin1(entry.style), dataUri);
            }
            return css;
#endif
        }();
        return cached;
    }

    QString inlinedMainCss()
    {
        static const QString cached = readResourceText(QStringLiteral(":/netzac/html/global/main.css"));
        return cached;
    }

    QString inlinedSvgDataUri(const QString &resPath)
    {
        QFile svg(resPath);
        if (!svg.open(QIODevice::ReadOnly))
            return QString();
        return QStringLiteral("data:image/svg+xml;base64,") + QString::fromLatin1(svg.readAll().toBase64());
    }

    QString resolveInternalHtmlAssets(QString html)
    {
        const QString cloecoal = inlinedCloecoalCss();
        const QString jetbrains = inlinedJetBrainsMonoCss();
        const QString mainCss = inlinedMainCss();
        static const QString logoUri = inlinedSvgDataUri(QStringLiteral(":/netzac/html/global/netzac-animated.svg"));
        static const QString errDangerUri = inlinedSvgDataUri(QStringLiteral(":/netzac/html/global/error-icon-danger.svg"));
        static const QString errWarnUri = inlinedSvgDataUri(QStringLiteral(":/netzac/html/global/error-icon-warn.svg"));
        static const QString errInfoUri = inlinedSvgDataUri(QStringLiteral(":/netzac/html/global/error-icon-info.svg"));

        html.replace(
            QStringLiteral("<link rel=\"stylesheet\" href=\"../global/cloecoal.css\">"),
            cloecoal.isEmpty() ? QString() : QStringLiteral("<style>\n%1\n</style>").arg(cloecoal));
        html.replace(
            QStringLiteral("<link rel=\"stylesheet\" href=\"../global/jetbrainsmono.css\">"),
            jetbrains.isEmpty() ? QString() : QStringLiteral("<style>\n%1\n</style>").arg(jetbrains));
        html.replace(
            QStringLiteral("<link rel=\"stylesheet\" href=\"../global/main.css\">"),
            mainCss.isEmpty() ? QString() : QStringLiteral("<style>\n%1\n</style>").arg(mainCss));
        html.replace(
            QStringLiteral("../global/favicon.ico"),
            QStringLiteral("netzac-asset://global/favicon.ico"));
        if (!logoUri.isEmpty())
            html.replace(QStringLiteral("../global/netzac-animated.svg"), logoUri);
        if (!errDangerUri.isEmpty())
            html.replace(QStringLiteral("../global/error-icon-danger.svg"), errDangerUri);
        if (!errWarnUri.isEmpty())
            html.replace(QStringLiteral("../global/error-icon-warn.svg"), errWarnUri);
        if (!errInfoUri.isEmpty())
            html.replace(QStringLiteral("../global/error-icon-info.svg"), errInfoUri);
        return html;
    }

    QString retroHtmlPage(const QString &title, const QString &subtitle, const QString &bodyHtml)
    {
        const QString footer = ztr("Netzac Navigator 1.0");
        const QString tmpl = loadLocalizedHtmlResource(QStringLiteral("retro-page.html"));
        if (!tmpl.isEmpty())
            return resolveInternalHtmlAssets(
                tmpl.arg(title.toHtmlEscaped(), subtitle.toHtmlEscaped(), bodyHtml, footer));
        return QString();
    }

    QString navigatorStartHtmlPage(
        const QString &title,
        const QString &searchPlaceholder,
        const QString &searchBtnText,
        const QString &searchAction,
        const QString &searchParam)
    {
        const QString tmpl = loadLocalizedHtmlResource(QStringLiteral("index.html"));
        if (!tmpl.isEmpty())
        {
            return resolveInternalHtmlAssets(
                tmpl.arg(
                    title.toHtmlEscaped(),
                    searchPlaceholder.toHtmlEscaped(),
                    searchBtnText.toHtmlEscaped(),
                    searchAction.toHtmlEscaped(),
                    searchParam.toHtmlEscaped()));
        }
        return QString();
    }

    QString stripNetzacInjectedHtml(QString html)
    {
        static const QRegularExpression kInjectedStylesRe(
            QStringLiteral("<style\\b[^>]*\\bid\\s*=\\s*[\"'](?:zacos9-platinum-scrollbars|zacos9-custom-fonts)[\"'][^>]*>[\\s\\S]*?</style>\\s*"),
            QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression kInjectedPopupRe(
            QStringLiteral("<div\\b[^>]*\\bid\\s*=\\s*[\"']zacos9-pw-autofill-popup[\"'][^>]*>[\\s\\S]*?</div>\\s*"),
            QRegularExpression::CaseInsensitiveOption);
        html.remove(kInjectedStylesRe);
        html.remove(kInjectedPopupRe);
        return html;
    }

    QString prependDefaultScheme(const QString &input)
    {
        QString normalized = input;
        int splitIdx = normalized.size();
        for (const QChar delim : {QLatin1Char('/'), QLatin1Char('?'), QLatin1Char('#')})
        {
            const int idx = normalized.indexOf(delim);
            if (idx >= 0 && idx < splitIdx)
                splitIdx = idx;
        }
        const QString authority = normalized.left(splitIdx);
        if (!authority.startsWith(QLatin1Char('[')) && authority.count(QLatin1Char(':')) >= 2)
        {
            QHostAddress bareIpv6;
            if (bareIpv6.setAddress(authority) && bareIpv6.protocol() == QAbstractSocket::IPv6Protocol)
            {
                normalized = QLatin1Char('[') + authority + QLatin1Char(']') + normalized.mid(splitIdx);
            }
        }

        const QUrl probe(QStringLiteral("http://") + normalized);
        QString host = probe.host().trimmed().toLower();
        if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')) && host.size() > 2)
            host = host.mid(1, host.size() - 2);

        const bool isLocalhost = (host == QLatin1String("localhost")) || host.endsWith(QLatin1String(".localhost"));

        QHostAddress ipAddr;
        const bool isIp = ipAddr.setAddress(host) && ((ipAddr.protocol() == QAbstractSocket::IPv4Protocol && host.contains(QLatin1Char('.'))) || ipAddr.protocol() == QAbstractSocket::IPv6Protocol);

        const QString scheme = ((isLocalhost || isIp) && probe.port() != 443)
                                   ? QStringLiteral("http://")
                                   : QStringLiteral("https://");
        return scheme + normalized;
    }

    class SidebarCloseButton : public QPushButton
    {
    public:
        explicit SidebarCloseButton(QWidget *parent = nullptr)
            : QPushButton(parent)
        {
            setFixedSize(22, 20);
            setIcon(QIcon());
            setFocusPolicy(Qt::StrongFocus);
        }

    protected:
        void paintEvent(QPaintEvent * /*event*/) override
        {
            QPainter p(this);
            QStyleOptionButton opt;
            initStyleOption(&opt);
            opt.text.clear();
            opt.icon = QIcon();
            style()->drawControl(QStyle::CE_PushButtonBevel, &opt, &p, this);

            p.setRenderHint(QPainter::Antialiasing, false);
            const bool zacos9 = (activeUiTheme() == NetzacPreferences::UiTheme::Zacos9);
            const QColor ink = (isEnabled() && isDown() && zacos9)
                                   ? QColor(Qt::white)
                                   : palette().color(isEnabled() ? QPalette::Normal : QPalette::Disabled, QPalette::ButtonText);
            const int off = (isDown() && !zacos9) ? 1 : 0;

            const int x0 = (width() - 8) / 2 + off;
            const int y0 = (height() - 8) / 2 + off;
            for (int i = 0; i <= 6; ++i)
            {
                p.fillRect(x0 + i, y0 + i, 2, 2, ink);
                p.fillRect(x0 + 6 - i, y0 + i, 2, 2, ink);
            }
        }
    };

} // namespace

NetzacWindow::NetzacWindow(
    const QString &initialUrl,
    QWidget *parent,
    bool loadInitial)
    : NetzacWindow(initialUrl, parent, loadInitial, PopupOptions())
{
}

NetzacWindow::NetzacWindow(
    const QString &initialUrl,
    QWidget *parent,
    bool loadInitial,
    const PopupOptions &popupOpts,
    std::shared_ptr<QWebEngineProfile> privateProfile)
    : QMainWindow(parent), m_prefs(NetzacPreferences::load()), m_popupOpts(popupOpts), m_devToolsDetached(m_prefs.devToolsDetached), m_privateProfile(std::move(privateProfile))
{
    if (isPrivateWindow())
    {
        setProperty("netzacPrivateWindow", true);
        setAutoFillBackground(true);
        setPalette(makePrivateWindowPalette(qApp->palette()));
    }
    setWindowTitle(isPrivateWindow() ? ztr("Netzac (Private)") : ztr("Netzac"));
    setAcceptDrops(true);
    setMinimumSize(m_popupOpts.isPopup ? QSize(240, 180) : QSize(640, 400));
    resize(m_popupOpts.isPopup ? QSize(780, 560) : QSize(1024, 768));

    m_bookmarks = BookmarkStorage::load();
    if (!isPrivateWindow())
    {
        m_history = HistoryStorage::load();
        for (const HistoryEntry &h : m_history)
        {
            if (!m_visitedUrls.contains(h.url))
                m_visitedUrls.append(h.url);
        }
        for (const auto &entry : m_bookmarks)
        {
            if (!m_visitedUrls.contains(entry.second))
                m_visitedUrls.append(entry.second);
        }
    }

    m_tabStack = new QStackedWidget(this);
    m_tabBar = new PlatinumTabBar(this);
    m_tabBar->setCollapsed(m_prefs.leftTabsCollapsed);
    connect(m_tabBar, &PlatinumTabBar::collapsedChanged, this, [this](bool collapsed)
            {
        if (m_prefs.leftTabsCollapsed == collapsed)
            return;
        m_prefs.leftTabsCollapsed = collapsed;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs);
        if (m_leftChrome)
            m_leftChrome->updateGeometry(); });
    connect(m_tabBar, &PlatinumTabBar::currentChanged, this, &NetzacWindow::switchToTab);
    connect(m_tabBar, &PlatinumTabBar::tabCloseRequested, this, &NetzacWindow::closeTab);
    connect(m_tabBar, &PlatinumTabBar::newTabRequested, this, [this]()
            {
        newTab(m_prefs.homeUrl, true);
        focusLocationBar();
        QTimer::singleShot(0, this, &NetzacWindow::focusLocationBar); });
    connect(m_tabBar, &PlatinumTabBar::tabMoveRequested, this, &NetzacWindow::moveTab);
    connect(m_tabBar, &PlatinumTabBar::tabDetachRequested, this, &NetzacWindow::detachTab);
    connect(m_tabBar, &PlatinumTabBar::tabTransferRequested, this, &NetzacWindow::transferTabTo);
    connect(m_tabBar, &PlatinumTabBar::tabContextMenuRequested, this, &NetzacWindow::showTabContextMenu);

    buildMenus();
    buildToolbars();
    buildCentralArea();
    buildStatusBar();

    m_fsHideTimer.setSingleShot(true);
    m_fsHideTimer.setInterval(2000);
    connect(&m_fsHideTimer, &QTimer::timeout, this, [this]()
            {
        if (isFullScreen())
            slideFullScreenChrome(false); });

    m_fsRevealTimer.setSingleShot(true);
    m_fsRevealTimer.setInterval(350);
    connect(&m_fsRevealTimer, &QTimer::timeout, this, [this]()
            {
        if (isFullScreen() && m_fsChromeHidden)
            slideFullScreenChrome(true); });

    m_fsMousePollTimer.setInterval(80);
    connect(&m_fsMousePollTimer, &QTimer::timeout, this, [this]()
            {
        if (!isFullScreen())
            return;
        updateFullScreenMouseState(mapFromGlobal(QCursor::pos())); });

    bool restoredSession = false;
    if (loadInitial && initialUrl.isEmpty() && !m_popupOpts.isPopup && !isPrivateWindow() && m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && m_prefs.startupMode == NetzacPreferences::StartupMode::RestoreLastPage && !m_prefs.lastTabs.isEmpty())
    {
        const int targetTab = qBound(0, m_prefs.lastActiveTab, int(m_prefs.lastTabs.size()) - 1);
        for (int i = 0; i < m_prefs.lastTabs.size(); ++i)
            createTabInternal(m_prefs.lastTabs.at(i), i == targetTab, true);
        if (targetTab != m_currentTabIndex)
            switchToTab(targetTab);
        else
            syncUiToCurrentTab();
        restoredSession = true;
    }
    else
    {
        QString startTarget = initialUrl;
        if (loadInitial && startTarget.isEmpty())
        {
            if (!isPrivateWindow() && m_prefs.startupMode == NetzacPreferences::StartupMode::RestoreLastPage && !m_prefs.lastUrl.isEmpty())
            {
                startTarget = m_prefs.lastUrl;
                restoredSession = true;
            }
            else
            {
                startTarget = m_prefs.homeUrl;
            }
        }
        createTabInternal(startTarget, true, loadInitial);
    }
    updateTabBarPlacement();
    syncSitesSidebarUi();
    applyPopupRestrictions();
    if (isPrivateWindow())
    {
        const QPalette privPal = makePrivateWindowPalette(qApp->palette());
        setPalette(privPal);
        for (QWidget *child : findChildren<QWidget *>())
        {
            if (!isInsideWebEngineView(child))
                child->setPalette(privPal);
        }
    }
    const BrowserTab *activeTab = currentTab();
    const QString activeUrl = activeTab ? activeTab->currentUrl.trimmed() : QString();
    const bool activeIsStartPage = activeUrl.isEmpty()
        || activeUrl.compare(QLatin1String("about:netzac"), Qt::CaseInsensitive) == 0
        || activeUrl.compare(QLatin1String("about:navigator"), Qt::CaseInsensitive) == 0;
    if (!m_popupOpts.isPopup && !m_popupOpts.hideToolbar && loadInitial && initialUrl.isEmpty()
        && (!restoredSession || activeIsStartPage))
    {
        QTimer::singleShot(0, this, &NetzacWindow::focusLocationBar);
    }

    connect(
        PreferencesBus::instance(),
        &PreferencesBus::preferencesChanged,
        this,
        &NetzacWindow::applyPreferences);

    m_freezeTimer.setSingleShot(true);
    m_freezeTimer.setInterval(HibernationManager::kFreezeDelayMs);
    connect(&m_freezeTimer, &QTimer::timeout, this, &NetzacWindow::handleFreezeTimeout);

    m_discardTimer.setSingleShot(true);
    m_discardTimer.setInterval(HibernationManager::kDiscardDelayMs);
    connect(&m_discardTimer, &QTimer::timeout, this, &NetzacWindow::handleDiscardTimeout);

    m_bgTabSweepTimer.setInterval(60 * 1000);
    connect(&m_bgTabSweepTimer, &QTimer::timeout, this, &NetzacWindow::sweepBackgroundTabs);
    m_bgTabSweepTimer.start();

    connect(
        HibernationManager::instance(),
        &HibernationManager::lowMemoryDetected,
        this,
        &NetzacWindow::handleLowMemoryPressure);

    if (!m_popupOpts.isPopup && !m_prefs.defaultBrowserPrompted)
    {
        QTimer::singleShot(350, this, &NetzacWindow::promptDefaultBrowserIfNeeded);
    }
    if (!m_popupOpts.isPopup && !m_prefs.whatsNewSuppressed)
    {
        QTimer::singleShot(650, this, &NetzacWindow::checkWhatsNewIfNeeded);
    }
}

NetzacWindow::~NetzacWindow()
{
    unregisterWaylandAppMenu(this);
    for (BrowserTab &tab : m_tabs)
    {
        if (tab.showingTerminal || !tab.terminalBridge.isNull())
            detachTerminalFromPage(tab.page, tab.view, &tab.terminalBridge);
        tab.showingTerminal = false;
    }
    if (m_sitesSidebarView)
    {
        detachTerminalFromPage(
            qobject_cast<NetzacWebPage *>(m_sitesSidebarView->page()),
            m_sitesSidebarView,
            &m_sitesSidebarTerminalBridge);
    }
    m_sitesSidebarShowingTerminal = false;
    closeDevTools();
    delete m_devToolsWindow;
    m_devToolsWindow = nullptr;
    m_freezeTimer.stop();
    m_discardTimer.stop();
    m_bgTabSweepTimer.stop();
    m_fsHideTimer.stop();
    m_fsRevealTimer.stop();
    m_fsMousePollTimer.stop();
    if (m_fsEventFilterInstalled && QApplication::instance())
    {
        QApplication::instance()->removeEventFilter(this);
        m_fsEventFilterInstalled = false;
    }
}

QWebEngineProfile *NetzacWindow::activeProfile() const
{
    return m_privateProfile ? m_privateProfile.get() : netzacProfile();
}

NetzacWebView *NetzacWindow::webView() const
{
    const BrowserTab *tab = currentTab();
    return tab ? tab->view : nullptr;
}

NetzacWebPage *NetzacWindow::webPage() const
{
    const BrowserTab *tab = currentTab();
    return tab ? tab->page : nullptr;
}

CalmModeController *NetzacWindow::calmController() const
{
    const BrowserTab *tab = currentTab();
    return tab ? tab->calm : nullptr;
}

NetzacWindow::BrowserTab *NetzacWindow::currentTab()
{
    if (m_currentTabIndex < 0 || m_currentTabIndex >= m_tabs.size())
        return nullptr;
    return &m_tabs[m_currentTabIndex];
}

const NetzacWindow::BrowserTab *NetzacWindow::currentTab() const
{
    if (m_currentTabIndex < 0 || m_currentTabIndex >= m_tabs.size())
        return nullptr;
    return &m_tabs[m_currentTabIndex];
}

int NetzacWindow::indexOfView(const NetzacWebView *view) const
{
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (m_tabs[i].view == view)
            return i;
    }
    return -1;
}

void NetzacWindow::closeEvent(QCloseEvent *event)
{
    closeDevTools();
    if (!isPrivateWindow())
    {
        HistoryStorage::save(m_history);
        if (!m_popupOpts.isPopup && !m_tabs.isEmpty())
        {
            QStringList tabUrls;
            tabUrls.reserve(m_tabs.size());
            for (const BrowserTab &tab : m_tabs)
                tabUrls.append(tab.currentUrl);
            NetzacPreferences::saveLastTabs(tabUrls, m_currentTabIndex);
        }
    }
    unregisterWaylandAppMenu(this);
    QMainWindow::closeEvent(event);
}

bool NetzacWindow::canAcceptDroppedTabs() const
{
    return !m_popupOpts.isPopup && !m_popupOpts.hideToolbar && m_tabBar && m_tabBar->isVisible();
}

void NetzacWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!canAcceptDroppedTabs() || !PlatinumTabBar::isTabDragMime(event->mimeData()) || PlatinumTabBar::activeDragSource() == m_tabBar)
    {
        event->ignore();
        return;
    }
    const QPoint barPos = m_tabBar->mapFrom(this, event->position().toPoint());
    m_tabBar->setExternalDropIndex(m_tabBar->dropIndexForPos(barPos));
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void NetzacWindow::dragMoveEvent(QDragMoveEvent *event)
{
    if (!canAcceptDroppedTabs() || !PlatinumTabBar::isTabDragMime(event->mimeData()) || PlatinumTabBar::activeDragSource() == m_tabBar)
    {
        if (m_tabBar)
            m_tabBar->clearExternalDropIndex();
        event->ignore();
        return;
    }
    const QPoint barPos = m_tabBar->mapFrom(this, event->position().toPoint());
    m_tabBar->setExternalDropIndex(m_tabBar->dropIndexForPos(barPos));
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void NetzacWindow::dragLeaveEvent(QDragLeaveEvent *event)
{
    if (m_tabBar)
        m_tabBar->clearExternalDropIndex();
    QMainWindow::dragLeaveEvent(event);
}

void NetzacWindow::dropEvent(QDropEvent *event)
{
    if (!canAcceptDroppedTabs() || !PlatinumTabBar::isTabDragMime(event->mimeData()) || PlatinumTabBar::activeDragSource() == m_tabBar)
    {
        if (m_tabBar)
            m_tabBar->clearExternalDropIndex();
        event->ignore();
        return;
    }
    const QPoint barPos = m_tabBar->mapFrom(this, event->position().toPoint());
    if (m_tabBar->acceptExternalDrop(barPos))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }
    else
    {
        event->ignore();
    }
}

QAction *NetzacWindow::addMenuAction(QMenu *menu, const QString &text, const QKeySequence &shortcut)
{
    auto *act = new QAction(text, this);
    if (!shortcut.isEmpty())
    {
        act->setShortcut(shortcut);
        addAction(act);
    }
    menu->addAction(act);
    return act;
}

QAction *NetzacWindow::addCheckableAction(QMenu *menu, const QString &text, bool checked)
{
    auto *act = new QAction(text, this);
    act->setCheckable(true);
    act->setChecked(checked);
    menu->addAction(act);
    return act;
}

void NetzacWindow::buildMenus()
{
#if defined(Q_OS_WIN)
    m_menuBar = new QMenuBar(this);
    QMenuBar *mb = m_menuBar;
#else
    QMenuBar *mb = menuBar();
#endif

    // File
    QMenu *fileMenu = mb->addMenu(ztr("File"));
    connect(addMenuAction(fileMenu, ztr("New Navigator Window"), QKeySequence::New),
            &QAction::triggered, this, &NetzacWindow::newWindow);
    connect(addMenuAction(fileMenu, ztr("New Private Window"), QKeySequence(QStringLiteral("Ctrl+Shift+N"))),
            &QAction::triggered, this, &NetzacWindow::newPrivateWindow);
    m_actNewTab = addMenuAction(fileMenu, ztr("New Tab"), QKeySequence(QStringLiteral("Ctrl+T")));
    connect(m_actNewTab, &QAction::triggered, this, [this]()
            {
        if (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && !m_popupOpts.isPopup) {
            newTab(m_prefs.homeUrl, true);
            focusLocationBar();
            QTimer::singleShot(0, this, &NetzacWindow::focusLocationBar);
        } });
    m_actCloseTab = addMenuAction(fileMenu, ztr("Close Tab"), QKeySequence(QStringLiteral("Ctrl+W")));
    connect(m_actCloseTab, &QAction::triggered, this, [this]()
            {
        if (m_tabs.size() > 1)
            closeTab(m_currentTabIndex);
        else
            close(); });
    connect(addMenuAction(fileMenu, ztr("Open Page..."), QKeySequence::Open),
            &QAction::triggered, this, &NetzacWindow::openLocationDialog);
    connect(addMenuAction(fileMenu, ztr("Save As..."), QKeySequence::Save),
            &QAction::triggered, this, &NetzacWindow::savePage);
    connect(addMenuAction(fileMenu, ztr("Save Page as PDF..."), QKeySequence(QStringLiteral("Ctrl+Shift+P"))),
            &QAction::triggered, this, &NetzacWindow::savePageAsPdf);
    fileMenu->addSeparator();
    connect(addMenuAction(fileMenu, ztr("Print..."), QKeySequence::Print),
            &QAction::triggered, this, &NetzacWindow::printPage);
    fileMenu->addSeparator();
    m_actCloseWindow = addMenuAction(fileMenu, ztr("Close"), QKeySequence(QStringLiteral("Ctrl+Shift+W")));
    connect(m_actCloseWindow, &QAction::triggered, this, &QWidget::close);
    connect(addMenuAction(fileMenu, ztr("Quit"), QKeySequence::Quit),
            &QAction::triggered, QApplication::instance(), &QApplication::closeAllWindows);

    // Edit
    QMenu *editMenu = mb->addMenu(ztr("Edit"));
    connect(addMenuAction(editMenu, ztr("Undo"), QKeySequence::Undo),
            &QAction::triggered, this, [this]()
            {
                if (auto *p = webPage()) p->triggerAction(QWebEnginePage::Undo); });
    editMenu->addSeparator();
    connect(addMenuAction(editMenu, ztr("Cut"), QKeySequence::Cut),
            &QAction::triggered, this, [this]()
            {
                if (auto *p = webPage()) p->triggerAction(QWebEnginePage::Cut); });
    connect(addMenuAction(editMenu, ztr("Copy"), QKeySequence::Copy),
            &QAction::triggered, this, [this]()
            {
                if (auto *p = webPage()) p->triggerAction(QWebEnginePage::Copy); });
    connect(addMenuAction(editMenu, ztr("Paste"), QKeySequence::Paste),
            &QAction::triggered, this, [this]()
            {
                if (auto *p = webPage()) p->triggerAction(QWebEnginePage::Paste); });
    connect(addMenuAction(editMenu, ztr("Select All"), QKeySequence::SelectAll),
            &QAction::triggered, this, [this]()
            {
                if (auto *p = webPage()) p->triggerAction(QWebEnginePage::SelectAll); });
    editMenu->addSeparator();
    QAction *findAct = addMenuAction(editMenu, ztr("Find in Page..."));
    findAct->setShortcuts({QKeySequence::Find, QKeySequence(QStringLiteral("F4"))});
    addAction(findAct);
    connect(findAct, &QAction::triggered, this, &NetzacWindow::showFindBar);
    connect(addMenuAction(editMenu, ztr("Find Again"), QKeySequence(QStringLiteral("Ctrl+G"))),
            &QAction::triggered, this, &NetzacWindow::findNext);
    editMenu->addSeparator();
    connect(addMenuAction(editMenu, ztr("Preferences...")),
            &QAction::triggered, this, &NetzacWindow::openPreferences);

    // View
    QMenu *viewMenu = mb->addMenu(ztr("View"));
    QMenu *showHideMenu = viewMenu->addMenu(ztr("Show/Hide"));
    m_actShowNav = addCheckableAction(showHideMenu, ztr("Navigation Toolbar"), m_prefs.showNavToolbar);
    m_actShowNavText = addCheckableAction(
        showHideMenu, ztr("Navigation Button Labels"), m_prefs.showNavButtonText);
    m_actShowLoc = addCheckableAction(showHideMenu, ztr("Location Toolbar"), m_prefs.showLocationToolbar);
    m_actShowPers = addCheckableAction(showHideMenu, ztr("Personal Toolbar"), m_prefs.showPersonalToolbar);
    m_actShowStatus = addCheckableAction(showHideMenu, ztr("Status Bar"), m_prefs.showStatusBar);
    m_actShowSitesSidebar = addCheckableAction(showHideMenu, ztr("Sites Sidebar"), m_prefs.showSitesSidebar);
    connect(m_actShowSitesSidebar, &QAction::triggered, this, [this](bool checked)
            {
        m_prefs.showSitesSidebar = checked;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });

    QMenu *tabsMenu = viewMenu->addMenu(ztr("Tabs & Links"));
    auto *linkModeGroup = new QActionGroup(this);
    m_actLinkModeTabs = addCheckableAction(
        tabsMenu,
        ztr("Open New Links in Tabs"),
        m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs);
    m_actLinkModeWindows = addCheckableAction(
        tabsMenu,
        ztr("Open New Links in New Windows"),
        m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Windows);
    linkModeGroup->addAction(m_actLinkModeTabs);
    linkModeGroup->addAction(m_actLinkModeWindows);

    tabsMenu->addSeparator();
    auto *tabStyleGroup = new QActionGroup(this);
    m_actTabStyleLeft = addCheckableAction(
        tabsMenu,
        ztr("Classic Left Tabs"),
        m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::IE45Left);
    m_actTabStyleTop = addCheckableAction(
        tabsMenu,
        ztr("Top Tabs (Below Personal Toolbar)"),
        m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::ChromeTop);
    tabStyleGroup->addAction(m_actTabStyleLeft);
    tabStyleGroup->addAction(m_actTabStyleTop);

    connect(m_actLinkModeTabs, &QAction::triggered, this, [this]()
            {
        m_prefs.linkOpenMode = NetzacPreferences::LinkOpenMode::Tabs;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actLinkModeWindows, &QAction::triggered, this, [this]()
            {
        m_prefs.linkOpenMode = NetzacPreferences::LinkOpenMode::Windows;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actTabStyleLeft, &QAction::triggered, this, [this]()
            {
        m_prefs.tabBarStyle = NetzacPreferences::TabBarStyle::IE45Left;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actTabStyleTop, &QAction::triggered, this, [this]()
            {
        m_prefs.tabBarStyle = NetzacPreferences::TabBarStyle::ChromeTop;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });

    viewMenu->addSeparator();
    m_actStopMenu = addMenuAction(viewMenu, ztr("Stop"), QKeySequence(QStringLiteral("Esc")));
    connect(m_actStopMenu, &QAction::triggered, this, [this]()
            {
        if (m_htmlFullScreenActive && m_htmlFullScreenPage) {
            m_htmlFullScreenPage->triggerAction(QWebEnginePage::ExitFullScreen);
            return;
        }
        if (auto *v = webView()) v->stop(); });
    QAction *reloadAct = addMenuAction(viewMenu, ztr("Reload"));
    reloadAct->setShortcuts({QKeySequence(QStringLiteral("Ctrl+R")), QKeySequence(QStringLiteral("F5"))});
    addAction(reloadAct);
    connect(reloadAct, &QAction::triggered, this, &NetzacWindow::reloadCurrentTab);
    m_actFullScreen = addCheckableAction(viewMenu, ztr("Full Screen"), false);
    m_actFullScreen->setShortcut(QKeySequence(QStringLiteral("F11")));
    addAction(m_actFullScreen);
    connect(m_actFullScreen, &QAction::triggered, this, &NetzacWindow::toggleFullScreen);

    QMenu *zoomMenu = viewMenu->addMenu(ztr("Zoom"));
    QAction *zoomInAct = addMenuAction(zoomMenu, ztr("Zoom In"));
    zoomInAct->setShortcuts({QKeySequence::ZoomIn, QKeySequence(QStringLiteral("Ctrl+="))});
    addAction(zoomInAct);
    connect(zoomInAct, &QAction::triggered, this, &NetzacWindow::zoomIn);
    QAction *zoomOutAct = addMenuAction(zoomMenu, ztr("Zoom Out"), QKeySequence::ZoomOut);
    connect(zoomOutAct, &QAction::triggered, this, &NetzacWindow::zoomOut);
    zoomMenu->addSeparator();
    QAction *zoomResetAct = addMenuAction(zoomMenu, ztr("Reset Zoom"), QKeySequence(QStringLiteral("Ctrl+0")));
    connect(zoomResetAct, &QAction::triggered, this, &NetzacWindow::resetZoom);

    viewMenu->addSeparator();
    m_actCalmMode = addCheckableAction(viewMenu, ztr("Calm Mode"), false);
    m_actCalmMode->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+C")));
    addAction(m_actCalmMode);
    connect(m_actCalmMode, &QAction::toggled, this, [this](bool enabled)
            {
        if (auto *c = calmController()) c->setEnabled(enabled); });
    viewMenu->addSeparator();
    connect(addMenuAction(viewMenu, ztr("Page Source"), QKeySequence(QStringLiteral("Ctrl+U"))),
            &QAction::triggered, this, &NetzacWindow::viewPageSource);
    connect(addMenuAction(viewMenu, ztr("Page Info"), QKeySequence(QStringLiteral("Ctrl+I"))),
            &QAction::triggered, this, &NetzacWindow::showPageInfo);
    QAction *inspectMenuAct = addMenuAction(viewMenu, ztr("Inspect"));
    inspectMenuAct->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Shift+I")), QKeySequence(QStringLiteral("F12"))});
    addAction(inspectMenuAct);
    connect(inspectMenuAct, &QAction::triggered, this, [this]()
            { openDevTools(false); });

    // Go
    m_goMenu = mb->addMenu(ztr("Go"));
    connect(m_goMenu, &QMenu::aboutToShow, this, &NetzacWindow::populateGoMenu);
    populateGoMenu();

    // Navigator
    QMenu *commMenu = mb->addMenu(ztr("Navigator"));
    connect(addMenuAction(commMenu, ztr("Navigator"), QKeySequence(QStringLiteral("Ctrl+1"))),
            &QAction::triggered, this, [this]()
            { navigateTo(QStringLiteral("about:netzac")); });
    connect(addMenuAction(commMenu, ztr("Mail"), QKeySequence(QStringLiteral("Ctrl+2"))),
            &QAction::triggered, this, [this]()
            { navigateTo(m_prefs.mailUrl.isEmpty() ? QStringLiteral("about:mail") : m_prefs.mailUrl); });
    connect(addMenuAction(commMenu, ztr("Chat"), QKeySequence(QStringLiteral("Ctrl+3"))),
            &QAction::triggered, this, [this]()
            { navigateTo(m_prefs.chatUrl.isEmpty() ? QStringLiteral("about:chat") : m_prefs.chatUrl); });
    connect(addMenuAction(commMenu, ztr("Git"), QKeySequence(QStringLiteral("Ctrl+4"))),
            &QAction::triggered, this, [this]()
            { navigateTo(m_prefs.gitUrl.isEmpty() ? QStringLiteral("about:git") : m_prefs.gitUrl); });
    connect(addMenuAction(commMenu, ztr("Terminal"), QKeySequence(QStringLiteral("Ctrl+5"))),
            &QAction::triggered, this, [this]()
            { navigateTo(QStringLiteral("about:terminal")); });
    commMenu->addSeparator();
    m_bookmarksMenu = commMenu->addMenu(ztr("Bookmarks"));
    connect(m_bookmarksMenu, &QMenu::aboutToShow, this, [this]()
            { populateBookmarksMenu(nullptr); });
    populateBookmarksMenu(nullptr);
    connect(addMenuAction(commMenu, ztr("History"), QKeySequence(QStringLiteral("Ctrl+H"))),
            &QAction::triggered, this, &NetzacWindow::showHistoryDialog);
    connect(addMenuAction(commMenu, ztr("Clear Browsing Data..."), QKeySequence(QStringLiteral("Ctrl+Shift+Del"))),
            &QAction::triggered, this, [this]()
            { showClearBrowsingDataDialog(this); });
    connect(addMenuAction(commMenu, ztr("Security Info")),
            &QAction::triggered, this, &NetzacWindow::showPageInfo);

    // Help
    QMenu *helpMenu = mb->addMenu(ztr("Help"));
    connect(addMenuAction(helpMenu, ztr("Help Contents"), QKeySequence::HelpContents),
            &QAction::triggered, this, [this]()
            { navigateTo(QStringLiteral("about:help")); });
    helpMenu->addSeparator();
    connect(addMenuAction(helpMenu, ztr("About Netzac...")),
            &QAction::triggered, this, &NetzacWindow::showAbout);
}

void NetzacWindow::populateGoMenu()
{
    m_goMenu->clear();
    NetzacWebView *view = webView();
    QWebEngineHistory *hist = view ? view->history() : nullptr;

    QAction *backAct = addMenuAction(m_goMenu, ztr("Back"), QKeySequence(QStringLiteral("Alt+Left")));
    if (view)
        connect(backAct, &QAction::triggered, view, &QWebEngineView::back);
    backAct->setEnabled(hist && hist->canGoBack());

    QAction *fwdAct = addMenuAction(m_goMenu, ztr("Forward"), QKeySequence(QStringLiteral("Alt+Right")));
    if (view)
        connect(fwdAct, &QAction::triggered, view, &QWebEngineView::forward);
    fwdAct->setEnabled(hist && hist->canGoForward());

    connect(addMenuAction(m_goMenu, ztr("Home"), QKeySequence(QStringLiteral("Alt+Home"))),
            &QAction::triggered, this, [this]()
            { navigateTo(m_prefs.homeUrl); });
    m_goMenu->addSeparator();
    connect(addMenuAction(m_goMenu, ztr("History..."), QKeySequence(QStringLiteral("Ctrl+H"))),
            &QAction::triggered, this, &NetzacWindow::showHistoryDialog);

    if (!hist)
        return;
    const QList<QWebEngineHistoryItem> items = hist->items();
    if (!items.isEmpty())
    {
        m_goMenu->addSeparator();
        const int cur = hist->currentItemIndex();
        const int total = int(items.size());
        const int start = qMax(0, total - 10);
        for (int realIdx = total - 1; realIdx >= start; --realIdx)
        {
            const QWebEngineHistoryItem &item = items.at(realIdx);
            QString label = item.title().isEmpty() ? item.url().toString() : item.title();
            if (label.size() > 42)
                label = label.left(39) + QStringLiteral("...");
            QAction *act = addCheckableAction(m_goMenu, label, realIdx == cur);
            connect(act, &QAction::triggered, this, [hist, item]()
                    { hist->goToItem(item); });
        }
    }
}

void NetzacWindow::populateBookmarksMenu(QMenu *targetMenu)
{
    QMenu *menu = targetMenu ? targetMenu : m_bookmarksMenu;
    menu->clear();
    connect(addMenuAction(menu, ztr("Add Bookmark"), QKeySequence(QStringLiteral("Ctrl+D"))),
            &QAction::triggered, this, &NetzacWindow::addCurrentBookmark);
    connect(addMenuAction(menu, ztr("Edit Bookmarks..."), QKeySequence(QStringLiteral("Ctrl+B"))),
            &QAction::triggered, this, &NetzacWindow::manageBookmarks);
    menu->addSeparator();
    for (const auto &entry : m_bookmarks)
    {
        QAction *act = menu->addAction(entry.first);
        act->setToolTip(entry.second);
        const QString url = entry.second;
        connect(act, &QAction::triggered, this, [this, url]()
                { navigateTo(url); });
    }
}

void NetzacWindow::buildToolbars()
{
    // 1. Navigation Toolbar: [Back][Forward][Home]  [Reload][Print][Find]  [Stop] ... [Z]
    auto *navBody = new QWidget();
    auto *navLay = new QHBoxLayout(navBody);
    navLay->setContentsMargins(0, 0, 0, 0);
    navLay->setSpacing(2);

    m_btnBack = new PlatinumNavButton(ztr("Back"), QStringLiteral("back"));
    m_btnBack->setToolTip(ztr("Go back one page (hold for history)"));
    connect(m_btnBack, &QPushButton::clicked, this, [this]()
            {
        if (auto *v = webView()) v->back(); });
    m_btnBack->setHistoryMenuProvider([this](QMenu &menu)
                                      { buildNavHistoryMenu(menu, true); });

    m_btnForward = new PlatinumNavButton(ztr("Forward"), QStringLiteral("forward"));
    m_btnForward->setToolTip(ztr("Go forward one page (hold for history)"));
    connect(m_btnForward, &QPushButton::clicked, this, [this]()
            {
        if (auto *v = webView()) v->forward(); });
    m_btnForward->setHistoryMenuProvider([this](QMenu &menu)
                                         { buildNavHistoryMenu(menu, false); });

    m_btnHome = new PlatinumNavButton(ztr("Home"), QStringLiteral("home"));
    m_btnHome->setToolTip(ztr("Go to Home page"));
    connect(m_btnHome, &QPushButton::clicked, this, [this]()
            { navigateTo(m_prefs.homeUrl); });

    m_btnReload = new PlatinumNavButton(ztr("Reload"), QStringLiteral("reload"));
    m_btnReload->setToolTip(ztr("Reload current page"));
    connect(m_btnReload, &QPushButton::clicked, this, &NetzacWindow::reloadCurrentTab);

    m_btnPdf = new PlatinumNavButton(ztr("PDF"), QStringLiteral("pdf"));
    m_btnPdf->setToolTip(ztr("Save this page as PDF"));
    connect(m_btnPdf, &QPushButton::clicked, this, &NetzacWindow::savePageAsPdf);

    m_btnPrint = new PlatinumNavButton(ztr("Print"), QStringLiteral("print"));
    m_btnPrint->setToolTip(ztr("Print this page"));
    connect(m_btnPrint, &QPushButton::clicked, this, &NetzacWindow::printPage);

    m_btnFind = new PlatinumNavButton(ztr("Find"), QStringLiteral("find"));
    m_btnFind->setToolTip(ztr("Find in current page"));
    connect(m_btnFind, &QPushButton::clicked, this, &NetzacWindow::showFindBar);

    m_btnStop = new PlatinumNavButton(ztr("Stop"), QStringLiteral("stop"));
    m_btnStop->setToolTip(ztr("Stop loading"));
    connect(m_btnStop, &QPushButton::clicked, this, [this]()
            {
        if (auto *v = webView()) v->stop(); });

    m_btnCalm = new PlatinumNavButton(ztr("Calm"), QStringLiteral("calm"));
    m_btnCalm->setCheckable(true);
    m_btnCalm->setToolTip(ztr("Toggle Calm mode (hold to choose Calm Mode or Reader Mode)"));
    connect(m_btnCalm, &QPushButton::toggled, this, [this](bool enabled)
            {
        if (auto *c = calmController()) c->setEnabled(enabled); });
    m_btnCalm->setHistoryMenuProvider([this](QMenu &menu)
                                      { buildCalmModeMenu(menu); });

    m_btnPrivate = new PlatinumNavButton(ztr("Private"), QStringLiteral("private"));
    m_btnPrivate->setToolTip(ztr("Open a new Private window"));
    connect(m_btnPrivate, &QPushButton::clicked, this, &NetzacWindow::newPrivateWindow);

    navLay->addWidget(m_btnBack);
    navLay->addWidget(m_btnForward);
    navLay->addWidget(m_btnHome);
    navLay->addSpacing(12);
    navLay->addWidget(m_btnReload);
    navLay->addWidget(m_btnPdf);
    navLay->addWidget(m_btnPrint);
    navLay->addWidget(m_btnFind);
    navLay->addSpacing(12);
    navLay->addWidget(m_btnStop);
    navLay->addSpacing(12);
    navLay->addWidget(m_btnCalm);
    navLay->addWidget(m_btnPrivate);

    navLay->addStretch(1);

    m_throbber = new NetzacThrobber();
    connect(m_throbber, &QPushButton::clicked, this, [this]()
            { navigateTo(QStringLiteral("about:netzac")); });
    navLay->addWidget(m_throbber);

    m_navToolbar = new CollapsibleToolbar(ztr("Navigation Toolbar"), navBody, this);

    // 2. Location Toolbar
    auto *locBody = new QWidget();
    auto *locLay = new QHBoxLayout(locBody);
    locLay->setContentsMargins(0, 1, 0, 1);
    locLay->setSpacing(6);

    m_btnBookmarks = new PlatinumCompactButton(ztr("Bookmarks"), QStringLiteral("bookmarks"), true);
    connect(m_btnBookmarks, &QPushButton::clicked, this, &NetzacWindow::showBookmarksPopup);
    locLay->addWidget(m_btnBookmarks);

    m_locationLabel = new QLabel(ztr("Netsite:"));
    m_locationLabel->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    locLay->addWidget(m_locationLabel);

    m_pageProxy = new PlatinumMiniIconButton(
        QStringLiteral("page"), ztr("Current page URL (click to bookmark)"));
    connect(m_pageProxy, &QPushButton::clicked, this, &NetzacWindow::addCurrentBookmark);
    locLay->addWidget(m_pageProxy);

    m_urlBar = new PlatinumLocationBar(m_visitedUrls);
    connect(m_urlBar, &PlatinumLocationBar::urlSubmitted, this, [this](const QString &url)
            {
        if (NetzacWebView *v = webView())
            v->setFocus();
        navigateTo(url); });
    locLay->addWidget(m_urlBar, 1);

    m_locToolbar = new CollapsibleToolbar(ztr("Location Toolbar"), locBody, this);

    // 3. Personal Toolbar
    m_persBody = new QWidget();
    m_persLay = new QHBoxLayout(m_persBody);
    m_persLay->setContentsMargins(0, 1, 0, 1);
    m_persLay->setSpacing(4);

    rebuildPersonalToolbar();

    m_persToolbar = new CollapsibleToolbar(ztr("Personal Toolbar"), m_persBody, this);

    m_navToolbar->setVisible(m_prefs.showNavToolbar);
    m_locToolbar->setVisible(m_prefs.showLocationToolbar);
    m_persToolbar->setVisible(m_prefs.showPersonalToolbar);

    connect(m_actShowNav, &QAction::triggered, this, [this](bool checked)
            {
        if (m_popupOpts.isPopup || m_popupOpts.hideToolbar)
            return;
        m_navToolbar->setVisible(checked);
        m_prefs.showNavToolbar = checked;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actShowNavText, &QAction::toggled, this, [this](bool showText)
            {
        m_prefs.showNavButtonText = showText;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actShowLoc, &QAction::triggered, this, [this](bool checked)
            {
        if (m_popupOpts.isPopup || m_popupOpts.hideToolbar)
            return;
        m_locToolbar->setVisible(checked);
        m_prefs.showLocationToolbar = checked;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    connect(m_actShowPers, &QAction::triggered, this, [this](bool checked)
            {
        if (m_popupOpts.isPopup || m_popupOpts.hideToolbar)
            return;
        m_persToolbar->setVisible(checked);
        m_preFsShowPers = checked;
        m_prefs.showPersonalToolbar = checked;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    applyNavToolbarCompact(m_prefs.showNavButtonText);
}

void NetzacWindow::rebuildPersonalToolbar()
{
    if (!m_persLay)
        return;

    while (QLayoutItem *child = m_persLay->takeAt(0))
    {
        if (QWidget *w = child->widget())
            w->deleteLater();
        delete child;
    }

    for (const auto &link : m_prefs.personalToolbar)
    {
        const bool isFolder = link.isFolder || link.icon == QLatin1String("folder");
        const QString iconName = isFolder
                                     ? QStringLiteral("folder")
                                     : (link.icon.isEmpty() ? QStringLiteral("page") : link.icon);
        auto *btn = new PlatinumCompactButton(link.title, iconName, isFolder);
        if (isPrivateWindow())
            btn->setPalette(palette());
        if (isFolder)
        {
            btn->setToolTip(ztr("%1 (%2 item(s))").arg(link.title).arg(link.children.size()));
            const QVector<NetzacPreferences::PersonalToolbarSubItem> children = link.children;
            connect(btn, &QPushButton::clicked, this, [this, btn, children]()
                    {
                QMenu menu(this);
                if (children.isEmpty()) {
                    QAction *emptyAct = menu.addAction(ztr("(Empty folder)"));
                    emptyAct->setEnabled(false);
                } else {
                    for (const auto &sub : children) {
                        QAction *act = menu.addAction(sub.title);
                        act->setToolTip(sub.url);
                        const QString targetUrl = sub.url;
                        connect(act, &QAction::triggered, this, [this, targetUrl]() {
                            navigateTo(targetUrl);
                        });
                    }
                }
                menu.exec(btn->mapToGlobal(QPoint(0, btn->height()))); });
        }
        else
        {
            btn->setToolTip(link.url);
            const QString targetUrl = link.url;
            connect(btn, &QPushButton::clicked, this, [this, targetUrl]()
                    { navigateTo(targetUrl); });
        }
        m_persLay->addWidget(btn);
    }

    m_persLay->addStretch(1);
}

void NetzacWindow::buildCentralArea()
{
    const bool priv = isPrivateWindow();
    auto *central = new QWidget(this);
    if (priv)
        central->setAutoFillBackground(true);
    m_rootLayout = new QVBoxLayout(central);
    m_rootLayout->setContentsMargins(0, 0, 0, 0);
    m_rootLayout->setSpacing(0);

    m_topChrome = new SlideChromeContainer(SlideChromeContainer::Edge::Top, central);
    if (priv)
    {
        m_topChrome->setAutoFillBackground(true);
        if (QWidget *tc = m_topChrome->contentWidget())
            tc->setAutoFillBackground(true);
    }
#if defined(Q_OS_WIN)
    if (m_menuBar)
        m_topChrome->addWidget(m_menuBar);
#endif
    m_topChrome->addWidget(m_navToolbar);
    m_topChrome->addWidget(m_locToolbar);
    m_topChrome->addWidget(m_persToolbar);
    m_rootLayout->addWidget(m_topChrome);

    auto *workspace = new QWidget(central);
    if (priv)
        workspace->setAutoFillBackground(true);
    m_workspaceLayout = new QHBoxLayout(workspace);
    m_workspaceLayout->setContentsMargins(0, 0, 0, 0);
    m_workspaceLayout->setSpacing(0);

    m_leftChrome = new SlideChromeContainer(SlideChromeContainer::Edge::Left, workspace);
    if (priv)
    {
        m_leftChrome->setAutoFillBackground(true);
        if (QWidget *lc = m_leftChrome->contentWidget())
            lc->setAutoFillBackground(true);
    }
    m_leftChrome->resetImmediate(false);
    m_workspaceLayout->addWidget(m_leftChrome);

    m_findBar = new QWidget(central);
    if (priv)
        m_findBar->setAutoFillBackground(true);
    auto *findLay = new QHBoxLayout(m_findBar);
    findLay->setContentsMargins(6, 3, 6, 3);
    findLay->setSpacing(6);
    findLay->addWidget(new QLabel(ztr("Find:"), m_findBar));
    m_findInput = new QLineEdit(m_findBar);
    m_findInput->setFixedWidth(220);
    connect(m_findInput, &QLineEdit::returnPressed, this, &NetzacWindow::findNext);
    findLay->addWidget(m_findInput);
    auto *findNextBtn = new QPushButton(ztr("Find Next"), m_findBar);
    findNextBtn->setIcon(QIcon());
    connect(findNextBtn, &QPushButton::clicked, this, &NetzacWindow::findNext);
    auto *findCloseBtn = new QPushButton(ztr("Done"), m_findBar);
    findCloseBtn->setIcon(QIcon());
    connect(findCloseBtn, &QPushButton::clicked, this, &NetzacWindow::hideFindBar);
    findLay->addWidget(findNextBtn);
    findLay->addWidget(findCloseBtn);
    findLay->addStretch(1);
    m_findBar->hide();

    m_viewportSplitter = new QSplitter(Qt::Vertical, workspace);
    m_viewportSplitter->setHandleWidth(5);
    m_viewportSplitter->setChildrenCollapsible(false);
    m_viewportSplitter->addWidget(m_tabStack);

    m_devToolsPane = new QWidget(m_viewportSplitter);
    auto *dtLay = new QVBoxLayout(m_devToolsPane);
    dtLay->setContentsMargins(0, 0, 0, 0);
    dtLay->setSpacing(0);
    auto *dtBar = new QWidget(m_devToolsPane);
    auto *dtBarLay = new QHBoxLayout(dtBar);
    dtBarLay->setContentsMargins(6, 3, 6, 3);
    dtBarLay->setSpacing(6);
    auto *dtTitle = new QLabel(ztr("Developer Tools"), dtBar);
    dtTitle->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 11, true));
    dtBarLay->addWidget(dtTitle);
    dtBarLay->addStretch(1);
    QPushButton *dtUndockBtn = makeDialogButton(ztr("Undock"), false, dtBar);
    dtUndockBtn->setFixedHeight(20);
    dtUndockBtn->setMinimumWidth(72);
    connect(dtUndockBtn, &QPushButton::clicked, this, [this]()
            { setDevToolsDetached(true); });
    dtBarLay->addWidget(dtUndockBtn);
    QPushButton *dtCloseBtn = makeDialogButton(ztr("Close"), false, dtBar);
    dtCloseBtn->setFixedHeight(20);
    dtCloseBtn->setMinimumWidth(68);
    connect(dtCloseBtn, &QPushButton::clicked, this, &NetzacWindow::closeDevTools);
    dtBarLay->addWidget(dtCloseBtn);
    dtLay->addWidget(dtBar);
    m_devToolsPane->hide();
    m_viewportSplitter->addWidget(m_devToolsPane);

    m_mainHorizontalSplitter = new QSplitter(Qt::Horizontal, workspace);
    m_mainHorizontalSplitter->setHandleWidth(5);
    m_mainHorizontalSplitter->setChildrenCollapsible(false);

    m_viewportFrame = new PlatinumViewportFrame(m_viewportSplitter, m_mainHorizontalSplitter);
    m_mainHorizontalSplitter->addWidget(m_viewportFrame);

    m_sitesSidebarPane = new QWidget(m_mainHorizontalSplitter);
    auto *sbLay = new QVBoxLayout(m_sitesSidebarPane);
    sbLay->setContentsMargins(0, 0, 0, 0);
    sbLay->setSpacing(0);
    auto *sbBar = new QWidget(m_sitesSidebarPane);
    auto *sbBarLay = new QHBoxLayout(sbBar);
    sbBarLay->setContentsMargins(6, 3, 6, 3);
    sbBarLay->setSpacing(4);
    m_sitesSidebarTitle = new QLabel(ztr("Sites Sidebar"), sbBar);
    m_sitesSidebarTitle->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 11, true));
    sbBarLay->addWidget(m_sitesSidebarTitle, 1);

    QPushButton *sbReloadBtn = makeDialogButton(ztr("Reload"), false, sbBar);
    sbReloadBtn->setFixedHeight(20);
    sbReloadBtn->setMinimumWidth(52);
    connect(sbReloadBtn, &QPushButton::clicked, this, [this]()
            {
        if (m_sitesSidebarShowingTerminal)
            loadTerminalInSitesSidebar();
        else if (m_sitesSidebarView)
            m_sitesSidebarView->reload(); });
    sbBarLay->addWidget(sbReloadBtn);

    QPushButton *sbTabBtn = makeDialogButton(ztr("Open in Tab"), false, sbBar);
    sbTabBtn->setFixedHeight(20);
    sbTabBtn->setMinimumWidth(78);
    connect(sbTabBtn, &QPushButton::clicked, this, [this]()
            {
        QString target;
        if (m_sitesSidebarShowingTerminal) {
            target = QStringLiteral("about:terminal");
        } else if (m_sitesSidebarView && m_sitesSidebarView->url().isValid()
            && !m_sitesSidebarView->url().isEmpty()) {
            target = m_sitesSidebarView->url().toString();
        } else if (m_sitesSidebarActiveIndex >= 0
            && m_sitesSidebarActiveIndex < m_prefs.sitesSidebarItems.size()) {
            target = m_prefs.sitesSidebarItems.at(m_sitesSidebarActiveIndex).url;
        }
        if (target.isEmpty())
            return;
        if (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && !m_popupOpts.isPopup)
            newTab(target, true);
        else
            navigateTo(target); });
    sbBarLay->addWidget(sbTabBtn);

    auto *sbCloseBtn = new SidebarCloseButton(sbBar);
    sbCloseBtn->setToolTip(ztr("Close"));
    connect(sbCloseBtn, &QPushButton::clicked, this, [this]()
            { setSitesSidebarExpanded(false); });
    sbBarLay->addWidget(sbCloseBtn);
    sbLay->addWidget(sbBar);

    m_sitesSidebarViewportHost = new QWidget(m_sitesSidebarPane);
    auto *sbHostLay = new QVBoxLayout(m_sitesSidebarViewportHost);
    sbHostLay->setContentsMargins(0, 0, 0, 0);
    sbHostLay->setSpacing(0);
    auto *sbFrame = new PlatinumViewportFrame(m_sitesSidebarViewportHost, m_sitesSidebarPane);
    sbLay->addWidget(sbFrame, 1);
    m_sitesSidebarPane->hide();
    m_mainHorizontalSplitter->addWidget(m_sitesSidebarPane);
    m_workspaceLayout->addWidget(m_mainHorizontalSplitter, 1);

    m_rightChrome = new SlideChromeContainer(SlideChromeContainer::Edge::Right, workspace);
    if (priv)
    {
        m_rightChrome->setAutoFillBackground(true);
        if (QWidget *rc = m_rightChrome->contentWidget())
            rc->setAutoFillBackground(true);
    }
    m_sitesSidebarRail = new PlatinumSitesSidebarRail(m_rightChrome->contentWidget());
    m_rightChrome->addWidget(m_sitesSidebarRail);
    m_sitesSidebarRail->show();
    m_rightChrome->resetImmediate(false);
    m_workspaceLayout->addWidget(m_rightChrome);

    connect(m_sitesSidebarRail, &PlatinumSitesSidebarRail::toggleExpandedRequested, this, [this]()
            {
        if (m_sitesSidebarExpanded) {
            setSitesSidebarExpanded(false);
            return;
        }
        if (m_prefs.sitesSidebarItems.isEmpty()) {
            openPreferencesAtCategory(PreferencesDialog::kCategorySitesSidebar);
            return;
        }
        const int target = (m_sitesSidebarActiveIndex >= 0
            && m_sitesSidebarActiveIndex < m_prefs.sitesSidebarItems.size())
            ? m_sitesSidebarActiveIndex
            : 0;
        setSitesSidebarExpanded(true, target); });
    connect(m_sitesSidebarRail, &PlatinumSitesSidebarRail::itemClicked, this, [this](int idx)
            {
        if (m_sitesSidebarExpanded && m_sitesSidebarActiveIndex == idx) {
            setSitesSidebarExpanded(false);
            return;
        }
        setSitesSidebarExpanded(true, idx); });
    connect(m_sitesSidebarRail, &PlatinumSitesSidebarRail::configureRequested, this, [this]()
            { openPreferencesAtCategory(PreferencesDialog::kCategorySitesSidebar); });

    m_rootLayout->addWidget(workspace, 1);
    m_rootLayout->addWidget(m_findBar);

    m_bottomChrome = new SlideChromeContainer(SlideChromeContainer::Edge::Bottom, central);
    if (priv)
    {
        m_bottomChrome->setAutoFillBackground(true);
        if (QWidget *bc = m_bottomChrome->contentWidget())
            bc->setAutoFillBackground(true);
    }
    m_rootLayout->addWidget(m_bottomChrome);

    setCentralWidget(central);
}

void NetzacWindow::buildStatusBar()
{
    m_status = new QStatusBar(m_bottomChrome ? m_bottomChrome->contentWidget() : this);
    if (isPrivateWindow())
        m_status->setAutoFillBackground(true);
    m_status->setSizeGripEnabled(true);
    m_status->setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 9));
    if (m_bottomChrome)
        m_bottomChrome->addWidget(m_status);
    else
        setStatusBar(m_status);

    m_statusSecurity = new PlatinumMiniIconButton(
        QStringLiteral("security_open"), ztr("Security Info"), m_status);
    connect(m_statusSecurity, &QPushButton::clicked, this, &NetzacWindow::showPageInfo);
    m_status->addWidget(m_statusSecurity);

    m_progressBar = new PlatinumProgressBar(m_status);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_status->addWidget(m_progressBar);

    m_statusLabel = new ElidingStatusLabel(ztr("Document: Done"), m_status);
    m_statusLabel->setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 9));
    m_status->addWidget(m_statusLabel, 1);

    auto *compBox = new QWidget(m_status);
    auto *compLay = new QHBoxLayout(compBox);
    compLay->setContentsMargins(2, 0, 2, 0);
    compLay->setSpacing(2);

    auto *bNav = new PlatinumMiniIconButton(QStringLiteral("navigator"), ztr("Navigator (Ctrl+1)"), compBox);
    connect(bNav, &QPushButton::clicked, this, [this]()
            { navigateTo(QStringLiteral("about:netzac")); });
    compLay->addWidget(bNav);

    auto *bMail = new PlatinumMiniIconButton(QStringLiteral("mail"), ztr("Mail (Ctrl+2)"), compBox);
    connect(bMail, &QPushButton::clicked, this, [this]()
            { navigateTo(m_prefs.mailUrl.isEmpty() ? QStringLiteral("about:mail") : m_prefs.mailUrl); });
    compLay->addWidget(bMail);

    auto *bChat = new PlatinumMiniIconButton(QStringLiteral("collabra"), ztr("Chat (Ctrl+3)"), compBox);
    connect(bChat, &QPushButton::clicked, this, [this]()
            { navigateTo(m_prefs.chatUrl.isEmpty() ? QStringLiteral("about:chat") : m_prefs.chatUrl); });
    compLay->addWidget(bChat);

    auto *bGit = new PlatinumMiniIconButton(QStringLiteral("composer"), ztr("Git (Ctrl+4)"), compBox);
    connect(bGit, &QPushButton::clicked, this, [this]()
            { navigateTo(m_prefs.gitUrl.isEmpty() ? QStringLiteral("about:git") : m_prefs.gitUrl); });
    compLay->addWidget(bGit);

    m_status->addPermanentWidget(compBox);

    m_status->setVisible(m_prefs.showStatusBar);
    connect(m_actShowStatus, &QAction::triggered, this, [this](bool checked)
            {
        m_status->setVisible(checked);
        m_prefs.showStatusBar = checked;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs); });
    updateNavStates();
}

int NetzacWindow::newTab(const QString &url, bool switchTo)
{
    if (m_prefs.linkOpenMode != NetzacPreferences::LinkOpenMode::Tabs || m_popupOpts.isPopup)
    {
        const QString target = url.isEmpty() ? m_prefs.homeUrl : url;
        auto *win = new NetzacWindow(target, nullptr, !target.isEmpty(), PopupOptions(), m_privateProfile);
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->show();
        win->raise();
        win->activateWindow();
        if (url.isEmpty() || url == m_prefs.homeUrl)
            QTimer::singleShot(0, win, &NetzacWindow::focusLocationBar);
        return -1;
    }
    return createTabInternal(url, switchTo, !url.isEmpty());
}

int NetzacWindow::createTabInternal(const QString &url, bool switchTo, bool loadInitial)
{
    auto *view = new NetzacWebView(m_tabStack);
    auto *page = new NetzacWebPage(activeProfile(), view);
    view->setPage(page);
    auto *calm = new CalmModeController(page, m_prefs.calm, view);

    view->setMinimumSize(240, 160);
    page->setBackgroundColor(Qt::white);
    page->settings()->setAttribute(QWebEngineSettings::AutoLoadImages, m_prefs.autoloadImages);
    page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, m_prefs.enableJavaScript);
    page->settings()->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    page->settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, !m_prefs.autoplayMedia);
    page->settings()->setAttribute(QWebEngineSettings::PluginsEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, true);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    page->settings()->setAttribute(QWebEngineSettings::BackForwardCacheEnabled, true);
#endif
    page->settings()->setAttribute(QWebEngineSettings::AutoLoadIconsForPage, true);
    page->settings()->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
    m_prefs.applyFontSettings(page->settings());
    if (m_popupOpts.hideScrollbars)
        page->settings()->setAttribute(QWebEngineSettings::ShowScrollBars, false);

    view->setWindowCreator([this, view](QWebEnginePage::WebWindowType type)
                           { return createBrowserWindow(view, type); });

    BrowserTab tab;
    tab.view = view;
    tab.page = page;
    tab.calm = calm;
    tab.currentUrl = url.isEmpty() ? m_prefs.homeUrl : url;
    tab.title = ztr("New Tab");
    if (!switchTo && m_currentTabIndex >= 0)
        tab.inactiveSinceMs = QDateTime::currentMSecsSinceEpoch();

    m_tabs.append(tab);
    const int idx = int(m_tabs.size()) - 1;
    m_tabStack->addWidget(view);
    m_tabBar->addTab(tab.title);
    connectTabSignals(view, page, calm);
    connect(page, &NetzacWebPage::credentialSubmitted, this, &NetzacWindow::handleCredentialSubmitted);

    if (switchTo || m_currentTabIndex < 0)
        switchToTab(idx);

    if (loadInitial && !url.isEmpty())
        navigateTab(&m_tabs[idx], url);

    return idx;
}

void NetzacWindow::moveTab(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_tabs.size() || to >= m_tabs.size())
        return;

    const BrowserTab tab = m_tabs.takeAt(from);
    m_tabs.insert(to, tab);

    if (m_currentTabIndex == from)
    {
        m_currentTabIndex = to;
    }
    else if (from < m_currentTabIndex && to >= m_currentTabIndex)
    {
        --m_currentTabIndex;
    }
    else if (from > m_currentTabIndex && to <= m_currentTabIndex)
    {
        ++m_currentTabIndex;
    }
    m_tabBar->moveTab(from, to);
}

void NetzacWindow::detachTab(int index, const QPoint &globalPos)
{
    if (index < 0 || index >= m_tabs.size() || m_tabs.size() <= 1 || m_popupOpts.isPopup)
        return;

    BrowserTab tab = m_tabs.at(index);
    if (m_htmlFullScreenActive && m_htmlFullScreenPage == tab.page)
    {
        tab.page->triggerAction(QWebEnginePage::ExitFullScreen);
        m_htmlFullScreenActive = false;
        m_htmlFullScreenPage = nullptr;
        if (!m_userFullScreen)
            exitFullScreenMode();
    }
    if (m_devToolsTargetPage == tab.page)
    {
        tab.page->setDevToolsPage(nullptr);
        m_devToolsTargetPage = nullptr;
    }
    disconnect(tab.view, nullptr, this, nullptr);
    disconnect(tab.page, nullptr, this, nullptr);
    disconnect(tab.calm, nullptr, this, nullptr);

    m_tabs.removeAt(index);
    m_tabStack->removeWidget(tab.view);
    m_tabBar->removeTab(index);

    int next = m_currentTabIndex;
    if (next == index)
        next = qMin(index, int(m_tabs.size()) - 1);
    else if (next > index)
        --next;
    if (next < 0 && !m_tabs.isEmpty())
        next = 0;
    m_currentTabIndex = -1;
    if (next >= 0 && next < m_tabs.size())
        switchToTab(next);

    auto *win = new NetzacWindow(QString(), nullptr, false, PopupOptions(), m_privateProfile);
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->clearTabsForAdoption();
    win->adoptTab(tab);
    win->resize(size());
    win->move(globalPos - QPoint(60, 16));
    win->show();
    win->raise();
    win->activateWindow();
}

void NetzacWindow::detachAllOtherTabsToWindows()
{
    if (m_popupOpts.isPopup || m_tabs.size() <= 1)
        return;

    const bool wasActive = isActiveWindow();
    const int keepIndex = (m_currentTabIndex >= 0 && m_currentTabIndex < m_tabs.size())
                              ? m_currentTabIndex
                              : 0;

    QVector<BrowserTab> detached;
    detached.reserve(m_tabs.size() - 1);
    for (int i = int(m_tabs.size()) - 1; i >= 0; --i)
    {
        if (i == keepIndex)
            continue;
        BrowserTab tab = m_tabs.at(i);
        if (m_htmlFullScreenActive && m_htmlFullScreenPage == tab.page)
        {
            tab.page->triggerAction(QWebEnginePage::ExitFullScreen);
            m_htmlFullScreenActive = false;
            m_htmlFullScreenPage = nullptr;
            if (!m_userFullScreen)
                exitFullScreenMode();
        }
        if (m_devToolsTargetPage == tab.page)
        {
            tab.page->setDevToolsPage(nullptr);
            m_devToolsTargetPage = nullptr;
        }
        disconnect(tab.view, nullptr, this, nullptr);
        disconnect(tab.page, nullptr, this, nullptr);
        disconnect(tab.calm, nullptr, this, nullptr);

        m_tabs.removeAt(i);
        m_tabStack->removeWidget(tab.view);
        m_tabBar->removeTab(i);
        detached.prepend(tab);
    }

    m_currentTabIndex = -1;
    if (!m_tabs.isEmpty())
        switchToTab(0);

    for (int i = 0; i < detached.size(); ++i)
    {
        auto *win = new NetzacWindow(QString(), nullptr, false, PopupOptions(), m_privateProfile);
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->clearTabsForAdoption();
        win->adoptTab(detached.at(i));
        win->resize(size());
        const int step = i + 1;
        win->move(pos() + QPoint(28 * step, 28 * step));
        win->show();
    }

    if (wasActive)
    {
        raise();
        activateWindow();
    }
}

void NetzacWindow::transferTabTo(int index, PlatinumTabBar *targetBar, int targetInsertIndex)
{
    if (index < 0 || index >= m_tabs.size() || m_popupOpts.isPopup || !targetBar)
        return;

    auto *targetWin = qobject_cast<NetzacWindow *>(targetBar->window());
    if (!targetWin || targetWin == this || !targetWin->canAcceptDroppedTabs() || targetWin->isPrivateWindow() != isPrivateWindow())
        return;

    BrowserTab tab = m_tabs.at(index);
    if (m_htmlFullScreenActive && m_htmlFullScreenPage == tab.page)
    {
        tab.page->triggerAction(QWebEnginePage::ExitFullScreen);
        m_htmlFullScreenActive = false;
        m_htmlFullScreenPage = nullptr;
        if (!m_userFullScreen)
            exitFullScreenMode();
    }
    if (m_devToolsTargetPage == tab.page)
    {
        tab.page->setDevToolsPage(nullptr);
        m_devToolsTargetPage = nullptr;
    }
    disconnect(tab.view, nullptr, this, nullptr);
    disconnect(tab.page, nullptr, this, nullptr);
    disconnect(tab.calm, nullptr, this, nullptr);

    m_tabs.removeAt(index);
    m_tabStack->removeWidget(tab.view);
    m_tabBar->removeTab(index);

    const bool emptyAfterTransfer = m_tabs.isEmpty();
    if (!emptyAfterTransfer)
    {
        int next = m_currentTabIndex;
        if (next == index)
            next = qMin(index, int(m_tabs.size()) - 1);
        else if (next > index)
            --next;
        if (next < 0)
            next = 0;
        m_currentTabIndex = -1;
        switchToTab(next);
    }
    else
    {
        m_currentTabIndex = -1;
    }

    targetWin->adoptTab(tab, targetInsertIndex);
    targetWin->raise();
    targetWin->activateWindow();

    if (emptyAfterTransfer)
        close();
}

void NetzacWindow::adoptTab(const BrowserTab &tab, int insertIndex)
{
    NetzacWebView *view = tab.view;
    view->setParent(m_tabStack);
    m_tabStack->addWidget(view);
    view->setWindowCreator([this, view](QWebEnginePage::WebWindowType type)
                           { return createBrowserWindow(view, type); });

    const int idx = (insertIndex < 0)
                        ? int(m_tabs.size())
                        : qBound(0, insertIndex, int(m_tabs.size()));
    m_tabs.insert(idx, tab);
    m_tabBar->insertTab(idx, tab.title);
    m_tabBar->setTabUrl(idx, tab.currentUrl);
    m_tabBar->setTabLoading(idx, tab.isLoading);
    m_tabBar->setTabIcon(idx, tab.icon);

    connectTabSignals(view, tab.page, tab.calm);
    connect(tab.page, &NetzacWebPage::credentialSubmitted, this, &NetzacWindow::handleCredentialSubmitted);

    m_currentTabIndex = -1;
    switchToTab(idx);
    updateTabBarPlacement();
}

void NetzacWindow::clearTabsForAdoption()
{
    while (!m_tabs.isEmpty())
    {
        BrowserTab tab = m_tabs.takeLast();
        if (tab.showingTerminal || !tab.terminalBridge.isNull())
            detachTerminalFromPage(tab.page, tab.view, &tab.terminalBridge);
        tab.showingTerminal = false;
        disconnect(tab.view, nullptr, this, nullptr);
        disconnect(tab.page, nullptr, this, nullptr);
        disconnect(tab.calm, nullptr, this, nullptr);
        m_tabStack->removeWidget(tab.view);
        tab.view->deleteLater();
    }
    while (m_tabBar->count() > 0)
        m_tabBar->removeTab(m_tabBar->count() - 1);
    m_currentTabIndex = -1;
}

void NetzacWindow::closeTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    if (m_tabs.size() <= 1)
    {
        close();
        return;
    }

    if (m_htmlFullScreenActive && m_htmlFullScreenPage == m_tabs.at(index).page)
    {
        m_tabs.at(index).page->triggerAction(QWebEnginePage::ExitFullScreen);
        m_htmlFullScreenActive = false;
        m_htmlFullScreenPage = nullptr;
        if (!m_userFullScreen)
            exitFullScreenMode();
    }

    BrowserTab removed = m_tabs.takeAt(index);
    if (removed.showingTerminal || !removed.terminalBridge.isNull())
        detachTerminalFromPage(removed.page, removed.view, &removed.terminalBridge);
    removed.showingTerminal = false;
    if (m_devToolsTargetPage == removed.page)
    {
        removed.page->setDevToolsPage(nullptr);
        m_devToolsTargetPage = nullptr;
    }
    m_tabStack->removeWidget(removed.view);
    m_tabBar->removeTab(index);
    removed.view->deleteLater();

    int nextIdx = m_currentTabIndex;
    if (nextIdx == index)
    {
        nextIdx = qMin(index, int(m_tabs.size()) - 1);
    }
    else if (nextIdx > index)
    {
        --nextIdx;
    }
    m_currentTabIndex = -1;
    switchToTab(nextIdx);
}

void NetzacWindow::switchToTab(int index)
{
    if (index < 0 || index >= m_tabs.size() || index == m_currentTabIndex)
        return;
    if (m_htmlFullScreenActive && m_htmlFullScreenPage && m_tabs.at(index).page != m_htmlFullScreenPage)
    {
        m_htmlFullScreenPage->triggerAction(QWebEnginePage::ExitFullScreen);
        m_htmlFullScreenActive = false;
        m_htmlFullScreenPage = nullptr;
        if (!m_userFullScreen)
            exitFullScreenMode();
    }
    if (m_currentTabIndex >= 0 && m_currentTabIndex < m_tabs.size())
        m_tabs[m_currentTabIndex].inactiveSinceMs = QDateTime::currentMSecsSinceEpoch();

    m_currentTabIndex = index;
    wakeTab(&m_tabs[index]);
    m_tabStack->setCurrentWidget(m_tabs[index].view);
    m_tabBar->setCurrentIndex(index);
    syncUiToCurrentTab();
    if (m_devToolsPane && m_devToolsPane->isVisible() && m_devToolsView && m_tabs[index].page)
    {
        if (m_devToolsTargetPage && m_devToolsTargetPage != m_tabs[index].page)
            m_devToolsTargetPage->setDevToolsPage(nullptr);
        m_tabs[index].page->setDevToolsPage(m_devToolsView->page());
        m_devToolsTargetPage = m_tabs[index].page;
    }
}

void NetzacWindow::syncUiToCurrentTab()
{
    const BrowserTab *tab = currentTab();
    if (!tab)
        return;

    const QString &urlStr = tab->currentUrl;
    m_urlBar->setText(urlStr);
    const bool isWeb = urlStr.startsWith(QLatin1String("http://")) || urlStr.startsWith(QLatin1String("https://"));
    m_locationLabel->setText(isWeb ? ztr("Netsite:") : ztr("Location:"));
    const bool isHttps = urlStr.startsWith(QLatin1String("https://"));
    m_statusSecurity->setIconName(isHttps ? QStringLiteral("security_locked") : QStringLiteral("security_open"));

    if (isPrivateWindow())
    {
        if (!tab->title.isEmpty())
            setWindowTitle(ztr("Netzac (Private): %1").arg(tab->title));
        else
            setWindowTitle(ztr("Netzac (Private)"));
    }
    else
    {
        if (!tab->title.isEmpty())
            setWindowTitle(ztr("Netzac: %1").arg(tab->title));
        else
            setWindowTitle(ztr("Netzac"));
    }

    m_throbber->setLoading(tab->isLoading);
    m_progressBar->setIndeterminate(tab->isLoading && tab->loadProgress <= 0);
    m_progressBar->setValue(tab->isLoading ? tab->loadProgress : 0);

    if (tab->isLoading)
    {
        m_statusLabel->setStatusText(
            tab->loadProgress > 0
                ? ztr("Loading: %1%").arg(tab->loadProgress)
                : ztr("Connecting to %1...").arg(urlStr));
    }
    else
    {
        m_statusLabel->setStatusText(
            (tab->calm && tab->calm->isAppliedOnCurrentPage())
                ? ztr("Document: Done — Calm Mode active")
                : ztr("Document: Done"));
    }

    if (m_btnCalm && tab->calm)
    {
        const QSignalBlocker blocker(m_btnCalm);
        m_btnCalm->setChecked(tab->calm->isEnabled());
        m_btnCalm->update();
    }
    if (m_actCalmMode && tab->calm)
    {
        const QSignalBlocker blocker(m_actCalmMode);
        m_actCalmMode->setChecked(tab->calm->isEnabled());
    }

    updateNavStates();
    syncLocationBarIcon();
}

void NetzacWindow::syncLocationBarIcon()
{
    if (!m_urlBar)
        return;
    const bool tabsMode = !m_popupOpts.isPopup && !m_popupOpts.hideToolbar && (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs);
    if (tabsMode)
    {
        m_urlBar->setPageIcon(QIcon());
        return;
    }
    const BrowserTab *tab = currentTab();
    m_urlBar->setPageIcon(tab ? tab->icon : QIcon());
}

void NetzacWindow::reloadCurrentTab()
{
    reloadTab(m_currentTabIndex);
}

void NetzacWindow::reloadTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    BrowserTab *tab = &m_tabs[index];
    if (!tab->view)
        return;
    if (tab->showingBuiltin && tab->currentUrl.startsWith(QLatin1String("about:"), Qt::CaseInsensitive))
    {
        loadBuiltinAbout(tab, tab->currentUrl);
        return;
    }
    if (tab->showingErrorPage && !tab->currentUrl.isEmpty() && !tab->currentUrl.startsWith(QLatin1String("data:"), Qt::CaseInsensitive))
    {
        tab->view->setUrl(QUrl::fromUserInput(tab->currentUrl));
        return;
    }
    tab->view->reload();
}

void NetzacWindow::showTabContextMenu(int index, const QPoint &globalPos)
{
    if (index < 0 || index >= m_tabs.size())
        return;

    const BrowserTab &targetTab = m_tabs.at(index);
    const QString targetUrl = targetTab.showingTerminal
                                  ? QStringLiteral("about:terminal")
                                  : targetTab.currentUrl.trimmed();
    QString targetTitle = targetTab.title.trimmed();
    if (targetTitle.isEmpty())
        targetTitle = QUrl(targetUrl).host().isEmpty() ? targetUrl : QUrl(targetUrl).host();

    QMenu menu(this);

    QAction *reloadAct = menu.addAction(ztr("Reload Tab"));
    connect(reloadAct, &QAction::triggered, this, [this, index]()
            { reloadTab(index); });

    QAction *newWinAct = menu.addAction(ztr("Open in New Window"));
    newWinAct->setEnabled(!m_popupOpts.isPopup && (m_tabs.size() > 1 || !targetUrl.isEmpty()));
    connect(newWinAct, &QAction::triggered, this, [this, index, globalPos, targetUrl]()
            {
        if (m_tabs.size() > 1) {
            detachTab(index, globalPos);
        } else if (!targetUrl.isEmpty()) {
            auto *win = new NetzacWindow(targetUrl, nullptr, false, PopupOptions(), m_privateProfile);
            win->setAttribute(Qt::WA_DeleteOnClose);
            win->resize(size());
            win->show();
            win->raise();
            win->activateWindow();
        } });

    QAction *dupAct = menu.addAction(ztr("Duplicate Tab"));
    connect(dupAct, &QAction::triggered, this, [this, index, targetUrl]()
            {
        const QString urlToOpen = targetUrl.isEmpty() ? m_prefs.homeUrl : targetUrl;
        const int newIdx = newTab(urlToOpen, true);
        if (newIdx > index + 1)
            moveTab(newIdx, index + 1); });

    bool alreadyInSidebar = false;
    for (const auto &entry : m_prefs.sitesSidebarItems)
    {
        if (entry.url.compare(targetUrl, Qt::CaseInsensitive) == 0)
        {
            alreadyInSidebar = true;
            break;
        }
    }
    QAction *sidebarAct = menu.addAction(ztr("Add to Sites Sidebar"));
    sidebarAct->setEnabled(!targetUrl.isEmpty() && !alreadyInSidebar);
    connect(sidebarAct, &QAction::triggered, this, [this, targetTitle, targetUrl]()
            {
        if (targetUrl.isEmpty())
            return;
        for (const auto &entry : m_prefs.sitesSidebarItems) {
            if (entry.url.compare(targetUrl, Qt::CaseInsensitive) == 0)
                return;
        }
        m_prefs.sitesSidebarItems.append({targetTitle.isEmpty() ? targetUrl : targetTitle, targetUrl});
        m_prefs.showSitesSidebar = true;
        m_prefs.save();
        syncSitesSidebarUi();
        if (m_statusLabel)
            m_statusLabel->setStatusText(ztr("Added \"%1\" to Sites Sidebar").arg(targetTitle)); });

    menu.addSeparator();

    QAction *closeAct = menu.addAction(ztr("Close Tab"));
    closeAct->setEnabled(m_tabs.size() > 1);
    connect(closeAct, &QAction::triggered, this, [this, index]()
            { closeTab(index); });

    QAction *closeOthersAct = menu.addAction(ztr("Close Other Tabs"));
    closeOthersAct->setEnabled(m_tabs.size() > 1);
    connect(closeOthersAct, &QAction::triggered, this, [this, index]()
            {
        for (int i = int(m_tabs.size()) - 1; i >= 0; --i) {
            if (i != index)
                closeTab(i);
        } });

    menu.exec(globalPos);
}

bool NetzacWindow::hasActiveLeftTabBar() const
{
    return m_leftChrome && m_tabBar && !m_popupOpts.isPopup && !m_popupOpts.hideToolbar && m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::IE45Left && !m_htmlFullScreenActive;
}

bool NetzacWindow::hasActiveSitesSidebar() const
{
    return m_rightChrome && m_sitesSidebarRail && !m_popupOpts.isPopup && !m_popupOpts.hideToolbar && m_prefs.showSitesSidebar && !m_htmlFullScreenActive;
}

void NetzacWindow::syncSitesSidebarUi()
{
    if (m_actShowSitesSidebar)
    {
        const bool enabled = !m_popupOpts.isPopup && !m_popupOpts.hideToolbar;
        m_actShowSitesSidebar->setEnabled(enabled);
        const QSignalBlocker b(m_actShowSitesSidebar);
        m_actShowSitesSidebar->setChecked(enabled && m_prefs.showSitesSidebar);
    }

    if (!m_sitesSidebarRail || !m_rightChrome)
        return;

    QVector<PlatinumSitesSidebarRail::Item> railItems;
    railItems.reserve(m_prefs.sitesSidebarItems.size());
    for (const auto &entry : m_prefs.sitesSidebarItems)
        railItems.append({entry.title, entry.url});
    m_sitesSidebarRail->setItems(railItems);

    if (!hasActiveSitesSidebar())
    {
        if (!m_htmlFullScreenActive)
            m_sitesSidebarExpanded = false;
        if (m_sitesSidebarPane)
            m_sitesSidebarPane->hide();
        m_sitesSidebarRail->setExpanded(false);
        m_rightChrome->resetImmediate(false);
        return;
    }

    m_sitesSidebarRail->show();
    const bool shouldShowRail = !(isFullScreen() && m_fsChromeHidden && !m_sitesSidebarExpanded);
    m_rightChrome->resetImmediate(shouldShowRail);

    if (m_sitesSidebarExpanded && m_prefs.sitesSidebarItems.isEmpty())
    {
        m_sitesSidebarExpanded = false;
        if (m_sitesSidebarPane)
            m_sitesSidebarPane->hide();
    }
    else if (m_sitesSidebarExpanded)
    {
        if (m_sitesSidebarActiveIndex < 0 || m_sitesSidebarActiveIndex >= m_prefs.sitesSidebarItems.size())
        {
            m_sitesSidebarActiveIndex = 0;
        }
        if (m_sitesSidebarTitle)
        {
            m_sitesSidebarTitle->setText(
                m_prefs.sitesSidebarItems.at(m_sitesSidebarActiveIndex).title);
        }
        if (m_sitesSidebarPane)
            m_sitesSidebarPane->show();
    }

    m_sitesSidebarRail->setExpanded(m_sitesSidebarExpanded);
    m_sitesSidebarRail->setActiveIndex(m_sitesSidebarActiveIndex);
}

void NetzacWindow::setSitesSidebarExpanded(bool expanded, int itemIndex)
{
    if (!m_sitesSidebarPane || !m_mainHorizontalSplitter || !m_sitesSidebarRail)
        return;

    if (!expanded || !hasActiveSitesSidebar() || m_prefs.sitesSidebarItems.isEmpty())
    {
        m_sitesSidebarExpanded = false;
        m_sitesSidebarPane->hide();
        m_sitesSidebarRail->setExpanded(false);
        if (isFullScreen() && m_fsChromeHidden && hasActiveSitesSidebar())
        {
            m_fsRevealTimer.stop();
            m_fsIgnoreRightHotZoneUntilLeave = true;
            m_rightChrome->slideTo(false, 260);
        }
        return;
    }

    int targetIdx = itemIndex;
    if (targetIdx < 0 || targetIdx >= m_prefs.sitesSidebarItems.size())
    {
        targetIdx = (m_sitesSidebarActiveIndex >= 0 && m_sitesSidebarActiveIndex < m_prefs.sitesSidebarItems.size())
                        ? m_sitesSidebarActiveIndex
                        : 0;
    }

    if (!m_sitesSidebarView && m_sitesSidebarViewportHost)
    {
        m_sitesSidebarView = new NetzacWebView(m_sitesSidebarViewportHost);
        auto *sbPage = new NetzacWebPage(activeProfile(), m_sitesSidebarView);
        sbPage->settings()->setAttribute(QWebEngineSettings::AutoLoadImages, m_prefs.autoloadImages);
        sbPage->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, m_prefs.enableJavaScript);
        sbPage->settings()->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
        sbPage->settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
        sbPage->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, !m_prefs.autoplayMedia);
        sbPage->settings()->setAttribute(QWebEngineSettings::PluginsEnabled, true);
        sbPage->settings()->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
        sbPage->settings()->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, true);
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        sbPage->settings()->setAttribute(QWebEngineSettings::BackForwardCacheEnabled, true);
#endif
        sbPage->settings()->setAttribute(QWebEngineSettings::AutoLoadIconsForPage, true);
        sbPage->settings()->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
        m_prefs.applyFontSettings(sbPage->settings());
        m_sitesSidebarView->setPage(sbPage);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        connect(sbPage, &QWebEnginePage::webAuthUxRequested, this, &NetzacWindow::handleWebAuthUxRequested);
#endif
        connect(sbPage, &NetzacWebPage::aboutTerminalRequested, this, [this]()
                { QTimer::singleShot(0, this, &NetzacWindow::loadTerminalInSitesSidebar); });
        connect(m_sitesSidebarView, &NetzacWebView::contextMenuRequested, this, [this](const WebContextMenuData &data)
                {
            if (m_sitesSidebarShowingTerminal && m_sitesSidebarView)
                showTerminalContextMenu(m_sitesSidebarView, data.globalPos, true); });
        m_sitesSidebarView->setWindowCreator([this](QWebEnginePage::WebWindowType type)
                                             { return createBrowserWindow(m_sitesSidebarView, type); });
        if (auto *hostLay = qobject_cast<QVBoxLayout *>(m_sitesSidebarViewportHost->layout()))
            hostLay->addWidget(m_sitesSidebarView, 1);
    }

    const NetzacPreferences::SitesSidebarItem &item = m_prefs.sitesSidebarItems.at(targetIdx);
    const bool switchingItem = (m_sitesSidebarActiveIndex != targetIdx);
    m_sitesSidebarActiveIndex = targetIdx;
    if (m_sitesSidebarTitle)
        m_sitesSidebarTitle->setText(item.title);

    if (m_sitesSidebarView && (switchingItem || m_sitesSidebarView->url().isEmpty()))
    {
        QString rawUrl = item.url.trimmed();
        if (rawUrl.compare(QLatin1String("about:terminal"), Qt::CaseInsensitive) == 0)
        {
            loadTerminalInSitesSidebar();
        }
        else
        {
            if (m_sitesSidebarShowingTerminal)
            {
                detachTerminalFromPage(
                    qobject_cast<NetzacWebPage *>(m_sitesSidebarView->page()),
                    m_sitesSidebarView,
                    &m_sitesSidebarTerminalBridge);
                m_sitesSidebarShowingTerminal = false;
            }
            if (auto *sbPage = qobject_cast<NetzacWebPage *>(m_sitesSidebarView->page()))
                sbPage->setBuiltInPage(false);
            if (!rawUrl.contains(QStringLiteral("://")) && !rawUrl.startsWith(QLatin1String("about:"), Qt::CaseInsensitive))
            {
                rawUrl = prependDefaultScheme(rawUrl);
            }
            m_sitesSidebarView->setUrl(QUrl::fromUserInput(rawUrl));
        }
    }

    const bool wasHidden = !m_sitesSidebarPane->isVisible();
    m_sitesSidebarExpanded = true;
    m_fsIgnoreRightHotZoneUntilLeave = false;
    if (m_rightChrome)
        m_rightChrome->resetImmediate(true);
    m_sitesSidebarPane->show();
    if (wasHidden)
    {
        const int totalW = qMax(640, m_mainHorizontalSplitter->width() > 0
                                         ? m_mainHorizontalSplitter->width()
                                         : width());
        const int paneW = qMax(220, totalW / 4);
        m_mainHorizontalSplitter->setSizes({qMax(240, totalW - paneW), paneW});
    }

    m_sitesSidebarRail->setExpanded(true);
    m_sitesSidebarRail->setActiveIndex(m_sitesSidebarActiveIndex);
}

void NetzacWindow::updateTabBarPlacement()
{
    if (!m_tabBar || !m_rootLayout || !m_workspaceLayout)
        return;

    const bool tabsMode = !m_popupOpts.isPopup && !m_popupOpts.hideToolbar && (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs);
    const bool showTabs = tabsMode && !m_htmlFullScreenActive;

    if (m_actTabStyleLeft)
        m_actTabStyleLeft->setEnabled(tabsMode);
    if (m_actTabStyleTop)
        m_actTabStyleTop->setEnabled(tabsMode);
    if (m_actNewTab)
    {
        m_actNewTab->setEnabled(tabsMode);
        m_actNewTab->setVisible(tabsMode);
    }
    if (m_actCloseTab)
    {
        m_actCloseTab->setEnabled(tabsMode);
        m_actCloseTab->setVisible(tabsMode);
    }
    if (m_actCloseWindow)
    {
        if (tabsMode)
        {
            m_actCloseWindow->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Shift+W"))});
        }
        else
        {
            m_actCloseWindow->setShortcuts({
                QKeySequence(QStringLiteral("Ctrl+W")),
                QKeySequence(QStringLiteral("Ctrl+Shift+W")),
            });
        }
    }

    m_rootLayout->removeWidget(m_tabBar);
    m_workspaceLayout->removeWidget(m_tabBar);
    if (m_leftChrome)
        m_leftChrome->removeWidget(m_tabBar);

    if (!showTabs)
    {
        m_tabBar->hide();
        if (m_leftChrome)
            m_leftChrome->resetImmediate(false);
        syncLocationBarIcon();
        return;
    }

    if (m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::IE45Left)
    {
        m_tabBar->setTabStyle(PlatinumTabBar::TabStyle::IE45Left);
        if (m_leftChrome)
        {
            m_leftChrome->addWidget(m_tabBar);
            m_tabBar->show();
            const bool shouldBeVisible = !(isFullScreen() && m_fsChromeHidden);
            m_leftChrome->resetImmediate(shouldBeVisible);
        }
        else
        {
            m_workspaceLayout->insertWidget(0, m_tabBar);
            m_tabBar->show();
        }
    }
    else
    {
        if (m_leftChrome)
            m_leftChrome->resetImmediate(false);
        m_tabBar->setTabStyle(PlatinumTabBar::TabStyle::ChromeTop);
        const int topIdx = m_topChrome ? m_rootLayout->indexOf(m_topChrome) : -1;
        m_rootLayout->insertWidget(topIdx >= 0 ? topIdx + 1 : 1, m_tabBar);
        m_tabBar->show();
    }
    syncLocationBarIcon();
}

void NetzacWindow::applyPopupRestrictions()
{
    if (m_popupOpts.isPopup || m_popupOpts.hideToolbar)
    {
        if (m_navToolbar)
            m_navToolbar->hide();
        if (m_persToolbar)
            m_persToolbar->hide();
        if (m_tabBar)
            m_tabBar->hide();
        if (m_leftChrome)
            m_leftChrome->resetImmediate(false);
        if (m_rightChrome)
            m_rightChrome->resetImmediate(false);
        if (m_sitesSidebarPane)
            m_sitesSidebarPane->hide();
        if (m_actShowSitesSidebar)
        {
            const QSignalBlocker b(m_actShowSitesSidebar);
            m_actShowSitesSidebar->setChecked(false);
            m_actShowSitesSidebar->setEnabled(false);
        }
        if (m_locToolbar)
            m_locToolbar->show();
        if (m_urlBar)
            m_urlBar->setReadOnly(true);
        if (m_btnBookmarks)
            m_btnBookmarks->hide();
        if (m_actShowNav)
        {
            const QSignalBlocker b(m_actShowNav);
            m_actShowNav->setChecked(false);
            m_actShowNav->setEnabled(false);
        }
        if (m_actShowPers)
        {
            const QSignalBlocker b(m_actShowPers);
            m_actShowPers->setChecked(false);
            m_actShowPers->setEnabled(false);
        }
        if (m_actShowLoc)
        {
            const QSignalBlocker b(m_actShowLoc);
            m_actShowLoc->setChecked(true);
            m_actShowLoc->setEnabled(false);
        }
    }

    if (m_popupOpts.geometry.isValid())
    {
        const int w = qMax(240, m_popupOpts.geometry.width());
        const int h = qMax(180, m_popupOpts.geometry.height());
        if (m_popupOpts.nonResizable)
            setFixedSize(w, h);
        else
            resize(w, h);
    }
    else if (m_popupOpts.nonResizable)
    {
        setFixedSize(size());
    }

    if (m_popupOpts.nonResizable && m_status)
        m_status->setSizeGripEnabled(false);
}

void NetzacWindow::applyNavToolbarCompact(bool showText)
{
    const QVector<PlatinumNavButton *> navButtons = {
        m_btnBack,
        m_btnForward,
        m_btnHome,
        m_btnReload,
        m_btnPdf,
        m_btnPrint,
        m_btnFind,
        m_btnStop,
        m_btnCalm,
        m_btnPrivate,
    };
    for (PlatinumNavButton *btn : navButtons)
    {
        if (btn)
            btn->setShowText(showText);
    }
    if (m_throbber)
        m_throbber->setCompact(!showText);
}

void NetzacWindow::toggleFullScreen()
{
    if (isFullScreen())
    {
        m_userFullScreen = false;
        if (m_htmlFullScreenActive && m_htmlFullScreenPage)
            m_htmlFullScreenPage->triggerAction(QWebEnginePage::ExitFullScreen);
        exitFullScreenMode();
    }
    else
    {
        m_userFullScreen = true;
        enterFullScreenMode(false);
    }
}

void NetzacWindow::enterFullScreenMode(bool fromHtmlApi)
{
    const bool alreadyFs = isFullScreen();
    if (!alreadyFs)
    {
        m_preFsWindowState = windowState();
        m_preFsShowPers = m_prefs.showPersonalToolbar;
        m_preFsShowNavText = m_prefs.showNavButtonText;
    }

    if (m_actFullScreen)
    {
        const QSignalBlocker b(m_actFullScreen);
        m_actFullScreen->setChecked(true);
    }
    if (m_persToolbar)
        m_persToolbar->setVisible(false);
    if (m_actShowPers)
    {
        const QSignalBlocker b(m_actShowPers);
        m_actShowPers->setChecked(false);
    }
    applyNavToolbarCompact(false);
    if (m_actShowNavText)
    {
        const QSignalBlocker b(m_actShowNavText);
        m_actShowNavText->setChecked(false);
    }

    if (fromHtmlApi)
    {
        if (m_tabBar)
            m_tabBar->hide();
        if (m_leftChrome)
            m_leftChrome->resetImmediate(false);
        if (m_sitesSidebarPane)
            m_sitesSidebarPane->hide();
        if (m_rightChrome)
            m_rightChrome->resetImmediate(false);
    }

    if (m_topChrome)
        m_topChrome->resetImmediate(true);
    if (hasActiveLeftTabBar())
        m_leftChrome->resetImmediate(true);
    if (hasActiveSitesSidebar())
        m_rightChrome->resetImmediate(true);
    if (m_bottomChrome)
        m_bottomChrome->resetImmediate(true);
    m_fsChromeHidden = false;
    m_fsIgnoreRightHotZoneUntilLeave = false;
    if (m_viewportFrame)
        m_viewportFrame->setBorderless(false);

    if (!alreadyFs)
    {
        m_enteringFullScreen = true;
        showFullScreen();
        m_enteringFullScreen = false;
    }

    if (!m_fsEventFilterInstalled && QApplication::instance())
    {
        QApplication::instance()->installEventFilter(this);
        m_fsEventFilterInstalled = true;
    }
    m_fsRevealTimer.stop();
    m_fsMousePollTimer.start();
    m_fsHideTimer.start(2000);
}

void NetzacWindow::exitFullScreenMode()
{
    m_fsHideTimer.stop();
    m_fsRevealTimer.stop();
    m_fsMousePollTimer.stop();

    if (m_fsEventFilterInstalled && QApplication::instance())
    {
        QApplication::instance()->removeEventFilter(this);
        m_fsEventFilterInstalled = false;
    }

    m_fsChromeHidden = false;
    m_fsIgnoreRightHotZoneUntilLeave = false;
    m_htmlFullScreenActive = false;
    m_htmlFullScreenPage = nullptr;
    m_userFullScreen = false;

    if (m_viewportFrame)
        m_viewportFrame->setBorderless(false);
    if (m_topChrome)
        m_topChrome->resetImmediate(true);
    if (hasActiveLeftTabBar())
        m_leftChrome->resetImmediate(true);
    if (hasActiveSitesSidebar())
        m_rightChrome->resetImmediate(true);
    if (m_bottomChrome)
        m_bottomChrome->resetImmediate(true);

    if (isFullScreen())
    {
        if (m_preFsWindowState & Qt::WindowMaximized)
            showMaximized();
        else
            showNormal();
    }

    if (m_actFullScreen)
    {
        const QSignalBlocker b(m_actFullScreen);
        m_actFullScreen->setChecked(false);
    }
    if (!m_popupOpts.isPopup && !m_popupOpts.hideToolbar)
    {
        if (m_persToolbar)
            m_persToolbar->setVisible(m_preFsShowPers);
        if (m_actShowPers)
        {
            const QSignalBlocker b(m_actShowPers);
            m_actShowPers->setChecked(m_preFsShowPers);
        }
    }
    applyNavToolbarCompact(m_preFsShowNavText);
    if (m_actShowNavText)
    {
        const QSignalBlocker b(m_actShowNavText);
        m_actShowNavText->setChecked(m_preFsShowNavText);
    }
    updateTabBarPlacement();
    syncSitesSidebarUi();
    if (m_sitesSidebarExpanded && hasActiveSitesSidebar() && m_sitesSidebarPane)
        m_sitesSidebarPane->show();
}

void NetzacWindow::slideFullScreenChrome(bool visible)
{
    if (!isFullScreen())
        return;

    m_fsChromeHidden = !visible;
    if (m_topChrome)
        m_topChrome->slideTo(visible, 260);
    if (hasActiveLeftTabBar())
        m_leftChrome->slideTo(visible, 260);
    if (hasActiveSitesSidebar())
    {
        if (m_sitesSidebarExpanded)
        {
            m_rightChrome->resetImmediate(true);
            if (m_sitesSidebarPane && !m_sitesSidebarPane->isVisible())
                m_sitesSidebarPane->show();
        }
        else
        {
            m_rightChrome->slideTo(visible, 260);
            if (m_sitesSidebarPane)
                m_sitesSidebarPane->hide();
        }
    }
    if (m_bottomChrome)
        m_bottomChrome->slideTo(visible, 260);
    if (m_viewportFrame)
        m_viewportFrame->setBorderless(m_htmlFullScreenActive && !visible);

    if (visible)
    {
        m_fsRevealTimer.stop();
        updateFullScreenMouseState(mapFromGlobal(QCursor::pos()));
    }
    else
    {
        m_fsHideTimer.stop();
    }
}

void NetzacWindow::updateFullScreenMouseState(const QPoint &localPos)
{
    if (!isFullScreen())
        return;

    m_fsLastMousePos = localPos;
    const bool insideWindow = localPos.x() >= 0 && localPos.x() < width() && localPos.y() >= 0 && localPos.y() < height();

    if (m_fsChromeHidden)
    {
        const bool inUpperHotZone = insideWindow && isActiveWindow() && localPos.y() <= 14;
        const bool inLeftHotZone = insideWindow && isActiveWindow() && hasActiveLeftTabBar() && localPos.x() <= 14;
        const bool rawRightHotZone = insideWindow && isActiveWindow() && hasActiveSitesSidebar() && !m_sitesSidebarExpanded && localPos.x() >= width() - 14;
        if (!rawRightHotZone)
            m_fsIgnoreRightHotZoneUntilLeave = false;
        const bool inRightHotZone = rawRightHotZone && !m_fsIgnoreRightHotZoneUntilLeave;
        if (inUpperHotZone || inLeftHotZone || inRightHotZone)
        {
            if (!m_fsRevealTimer.isActive())
                m_fsRevealTimer.start();
        }
        else
        {
            m_fsRevealTimer.stop();
        }
        return;
    }

    m_fsIgnoreRightHotZoneUntilLeave = false;
    const int topH = (m_topChrome && m_topChrome->isVisible()) ? m_topChrome->height() : 0;
    const int leftW = (m_leftChrome && m_leftChrome->isVisible()) ? m_leftChrome->width() : 0;
    const int rightRailW = (!m_sitesSidebarExpanded && m_rightChrome && m_rightChrome->isVisible())
                               ? m_rightChrome->width()
                               : 0;
    const int botH = (m_bottomChrome && m_bottomChrome->isVisible()) ? m_bottomChrome->height() : 0;
    const bool overTop = insideWindow && localPos.y() <= topH + 8;
    const bool overLeft = insideWindow && leftW > 0 && localPos.x() <= leftW + 8;
    const bool overRight = insideWindow && rightRailW > 0 && localPos.x() >= width() - rightRailW - 8;
    const bool overBottom = insideWindow && botH > 0 && localPos.y() >= height() - botH - 8;
    const bool popupOpen = (QApplication::activePopupWidget() != nullptr);
    const QWidget *fw = QApplication::focusWidget();
    const bool editingChrome = fw && ((m_urlBar && m_urlBar->isAncestorOf(fw)) || (m_findBar && m_findBar->isVisible() && m_findBar->isAncestorOf(fw)));
    const bool draggingTab = (m_tabBar && PlatinumTabBar::activeDragSource() == m_tabBar);

    if (overTop || overLeft || overRight || overBottom || popupOpen || editingChrome || draggingTab)
    {
        m_fsHideTimer.stop();
    }
    else if (!m_fsHideTimer.isActive())
    {
        m_fsHideTimer.start(2000);
    }
}

void NetzacWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (!event)
        return;

    if (event->type() == QEvent::ActivationChange)
    {
        if (isActiveWindow() && !isMinimized())
            registerWaylandAppMenu(this);
        const bool appActive = isActiveWindow() || (QApplication::activeWindow() != nullptr);
        if (appActive && !isMinimized())
            onWindowFocusGained();
        else
            onWindowFocusLost();
    }
    else if (event->type() == QEvent::WindowStateChange)
    {
        if (!m_enteringFullScreen && !isFullScreen() && (m_userFullScreen || m_htmlFullScreenActive || m_fsEventFilterInstalled))
        {
            if (m_htmlFullScreenActive && m_htmlFullScreenPage)
                m_htmlFullScreenPage->triggerAction(QWebEnginePage::ExitFullScreen);
            exitFullScreenMode();
        }
        if (isMinimized())
            onWindowFocusLost();
        else if (isActiveWindow())
            onWindowFocusGained();
    }
}

void NetzacWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    registerWaylandAppMenu(this);
    QTimer::singleShot(0, this, [this]()
                       {
        if (isVisible())
            registerWaylandAppMenu(this); });
    if (event && !event->spontaneous())
        QTimer::singleShot(0, this, &NetzacWindow::refreshChromeBackingStore);
}

void NetzacWindow::refreshChromeBackingStore()
{
    if (!isVisible())
        return;

    if (QMenuBar *mb = menuBar())
    {
        if (mb->isVisible())
            mb->update();
    }
    if (m_topChrome && m_topChrome->isVisible())
        m_topChrome->update();
    if (m_leftChrome && m_leftChrome->isVisible())
        m_leftChrome->update();
    if (m_rightChrome && m_rightChrome->isVisible())
        m_rightChrome->update();
    if (m_sitesSidebarPane && m_sitesSidebarPane->isVisible())
        m_sitesSidebarPane->update();
    if (m_tabBar && m_tabBar->isVisible())
        m_tabBar->update();
    if (m_bottomChrome && m_bottomChrome->isVisible())
        m_bottomChrome->update();
    if (m_findBar && m_findBar->isVisible())
        m_findBar->update();
    if (m_viewportFrame)
        m_viewportFrame->update();
    if (centralWidget())
        centralWidget()->update();
    update();
}

bool NetzacWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_devToolsWindow && event && event->type() == QEvent::Close)
    {
        closeDevTools();
        event->ignore();
        return true;
    }
    if (isFullScreen() && event)
    {
        if (event->type() == QEvent::MouseMove)
        {
            if (QWidget *w = qobject_cast<QWidget *>(watched))
            {
                if (w->window() == this)
                {
                    const auto *me = static_cast<const QMouseEvent *>(event);
                    updateFullScreenMouseState(mapFromGlobal(me->globalPosition().toPoint()));
                }
            }
        }
        else if (event->type() == QEvent::HoverMove)
        {
            if (QWidget *w = qobject_cast<QWidget *>(watched))
            {
                if (w->window() == this)
                {
                    const auto *he = static_cast<const QHoverEvent *>(event);
                    updateFullScreenMouseState(mapFromGlobal(he->globalPosition().toPoint()));
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void NetzacWindow::handleFullScreenRequested(
    NetzacWebView *view,
    NetzacWebPage *page,
    QWebEngineFullScreenRequest request)
{
    if (request.toggleOn())
    {
        const int idx = indexOfView(view);
        if (idx >= 0 && idx != m_currentTabIndex)
            switchToTab(idx);
        request.accept();
        m_htmlFullScreenActive = true;
        m_htmlFullScreenPage = page;
        enterFullScreenMode(true);
    }
    else
    {
        request.accept();
        m_htmlFullScreenActive = false;
        m_htmlFullScreenPage = nullptr;
        if (!m_userFullScreen)
        {
            exitFullScreenMode();
        }
        else
        {
            if (m_viewportFrame)
                m_viewportFrame->setBorderless(m_fsChromeHidden);
            updateTabBarPlacement();
            syncSitesSidebarUi();
        }
    }
}

void NetzacWindow::zoomIn()
{
    if (NetzacWebView *view = webView())
    {
        const qreal next = qMin<qreal>(3.0, view->zoomFactor() + 0.1);
        view->setZoomFactor(next);
        if (m_statusLabel)
            m_statusLabel->setStatusText(ztr("Zoom: %1%").arg(qRound(next * 100.0)));
    }
}

void NetzacWindow::zoomOut()
{
    if (NetzacWebView *view = webView())
    {
        const qreal next = qMax<qreal>(0.25, view->zoomFactor() - 0.1);
        view->setZoomFactor(next);
        if (m_statusLabel)
            m_statusLabel->setStatusText(ztr("Zoom: %1%").arg(qRound(next * 100.0)));
    }
}

void NetzacWindow::resetZoom()
{
    if (NetzacWebView *view = webView())
    {
        view->setZoomFactor(1.0);
        if (m_statusLabel)
            m_statusLabel->setStatusText(ztr("Zoom: 100%"));
    }
}

void NetzacWindow::promptDefaultBrowserIfNeeded()
{
    if (m_prefs.defaultBrowserPrompted)
        return;
    m_prefs.defaultBrowserPrompted = true;
    m_prefs.save();

#if defined(Q_OS_WIN)
    NetzacPreferences::ensureDesktopEntryRegistered();
#endif

    if (NetzacPreferences::isDefaultBrowser())
        return;

    PlatinumDialog dlg(this);
    dlg.setWindowTitle(ztr("Default Browser"));
#if defined(Q_OS_WIN)
    dlg.setFixedWidth(440);
#else
    dlg.setFixedWidth(400);
#endif

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(14, 14, 14, 14);
    lay->setSpacing(10);

    auto *topRow = new QHBoxLayout();
    auto *iconLbl = new QLabel(&dlg);
    iconLbl->setPixmap(makeAlertIcon(QStringLiteral("question"), 32));
    iconLbl->setAlignment(Qt::AlignTop);
#if defined(Q_OS_WIN)
    auto *msgLbl = new QLabel(
        ztr("Netzac Navigator is not currently set as your default web browser.\n\n"
            "Windows requires you to choose your default browser in Settings:\n"
            "1. Click \"Open Default Apps\" below.\n"
            "2. Find and select \"Netzac Navigator\" in the list.\n"
            "3. Click \"Set default\" (or assign HTTP, HTTPS, and .html links to Netzac)."),
        &dlg);
#else
    auto *msgLbl = new QLabel(
        ztr("Netzac Navigator is not currently set as your default web browser.\n\n"
            "Would you like to set Netzac as your default browser for web links?"),
        &dlg);
#endif
    msgLbl->setWordWrap(true);
    topRow->addWidget(iconLbl);
    topRow->addWidget(msgLbl, 1);
    lay->addLayout(topRow);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    QPushButton *noBtn = makeDialogButton(ztr("Not Now"), false, &dlg);
    connect(noBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
#if defined(Q_OS_WIN)
    QPushButton *yesBtn = makeDialogButton(ztr("Open Default Apps"), true, &dlg);
#else
    QPushButton *yesBtn = makeDialogButton(ztr("Set as Default"), true, &dlg);
#endif
    connect(yesBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(noBtn);
    btnRow->addWidget(yesBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() == QDialog::Accepted)
    {
        if (NetzacPreferences::setAsDefaultBrowser())
        {
            if (m_statusLabel)
            {
#if defined(Q_OS_WIN)
                m_statusLabel->setStatusText(ztr("Opened Windows Default Apps settings"));
#else
                m_statusLabel->setStatusText(ztr("Netzac set as default browser"));
#endif
            }
        }
    }
}

void NetzacWindow::checkWhatsNewIfNeeded()
{
    if (m_prefs.whatsNewSuppressed)
        return;

    const QString currentVersion = QCoreApplication::applicationVersion().trimmed();
    if (currentVersion.isEmpty() || m_prefs.lastSeenWhatsNewVersion == currentVersion)
        return;

    auto *nam = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl(QStringLiteral(
        "https://raw.githubusercontent.com/guimaraeslucas/netzac/main/WHATSNEW.txt")));
    req.setTransferTimeout(6000);
    QNetworkReply *reply = nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, nam, reply, currentVersion]()
            {
        reply->deleteLater();
        nam->deleteLater();

        if (reply->error() != QNetworkReply::NoError)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200)
            return;

        const QString notes = QString::fromUtf8(reply->readAll()).trimmed();
        if (notes.isEmpty())
            return;

        m_prefs.lastSeenWhatsNewVersion = currentVersion;
        m_prefs.save();

        WhatsNewDialog dlg(currentVersion, notes, this);
        dlg.exec();
        if (dlg.dontShowAgain()) {
            m_prefs.whatsNewSuppressed = true;
            m_prefs.save();
        } });
}

void NetzacWindow::connectTabSignals(NetzacWebView *view, NetzacWebPage *page, CalmModeController *calm)
{
    connect(view, &QWebEngineView::urlChanged, this, [this, view](const QUrl &qurl)
            { onTabUrlChanged(view, qurl); });
    connect(view, &QWebEngineView::titleChanged, this, [this, view](const QString &title)
            { onTabTitleChanged(view, title); });
    connect(view, &QWebEngineView::iconChanged, this, [this, view](const QIcon &icon)
            { onTabIconChanged(view, icon); });
    connect(view, &QWebEngineView::loadStarted, this, [this, view]()
            { onTabLoadStarted(view); });
    connect(view, &QWebEngineView::loadProgress, this, [this, view](int progress)
            { onTabLoadProgress(view, progress); });
    connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok)
            { onTabLoadFinished(view, ok); });
    connect(page, &QWebEnginePage::loadingChanged, this, [this, view](const QWebEngineLoadingInfo &info)
            { onTabLoadingChanged(view, info); });
    connect(page, &QWebEnginePage::linkHovered, this, [this, view](const QString &url)
            { onTabLinkHovered(view, url); });
    connect(page, &QWebEnginePage::windowCloseRequested, this, [this, view]()
            {
        const int idx = indexOfView(view);
        if (idx >= 0)
            closeTab(idx); });
    connect(page, &QWebEnginePage::geometryChangeRequested, this, [this](const QRect &geom)
            {
        if (!m_popupOpts.isPopup || !geom.isValid())
            return;
        const int w = qMax(240, geom.width());
        const int h = qMax(180, geom.height());
        if (m_popupOpts.nonResizable)
            setFixedSize(w, h);
        else
            resize(w, h); });
    connect(page, &NetzacWebPage::aboutTerminalRequested, this, [this, view]()
            {
        QPointer<NetzacWebView> viewPtr(view);
        QTimer::singleShot(0, this, [this, viewPtr]() {
            if (!viewPtr)
                return;
            const int idx = indexOfView(viewPtr.data());
            if (idx >= 0)
                loadBuiltinAbout(&m_tabs[idx], QStringLiteral("about:terminal"));
        }); });
    connect(view, &NetzacWebView::contextMenuRequested, this, &NetzacWindow::showWebContextMenu);
    connect(page, &QWebEnginePage::printRequested, this, [this, view]()
            {
        if (view == webView())
            printPage(); });
    connect(page, &QWebEnginePage::fullScreenRequested, this,
            [this, view, page](QWebEngineFullScreenRequest request)
            {
                handleFullScreenRequested(view, page, request);
            });
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(page, &QWebEnginePage::webAuthUxRequested, this, &NetzacWindow::handleWebAuthUxRequested);
#endif
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    connect(page, &QWebEnginePage::permissionRequested, this, &NetzacWindow::handlePermissionRequested);
#else
    connect(page, &QWebEnginePage::featurePermissionRequested, this,
            [this, page](const QUrl &origin, QWebEnginePage::Feature feature)
            {
                handleFeaturePermissionRequested(page, origin, feature);
            });
#endif
    connect(calm, &CalmModeController::enabledChanged, this, [this, view](bool enabled)
            { onCalmEnabledChanged(view, enabled); });
    connect(
        calm,
        &CalmModeController::evaluationFinished,
        this,
        [this, view](const CalmModeController::EvaluationReport &report)
        {
            onCalmEvaluationFinished(view, report);
        },
        Qt::QueuedConnection);
}

void NetzacWindow::setCalmModeEnabled(bool enabled)
{
    if (CalmModeController *c = calmController())
        c->setEnabled(enabled);
}

void NetzacWindow::onCalmEnabledChanged(NetzacWebView *view, bool enabled)
{
    if (indexOfView(view) != m_currentTabIndex)
        return;
    if (m_btnCalm)
    {
        const QSignalBlocker blocker(m_btnCalm);
        m_btnCalm->setChecked(enabled);
        m_btnCalm->update();
    }
    if (m_actCalmMode)
    {
        const QSignalBlocker blocker(m_actCalmMode);
        m_actCalmMode->setChecked(enabled);
    }
}

void NetzacWindow::onCalmEvaluationFinished(NetzacWebView *view, const CalmModeController::EvaluationReport &report)
{
    const int idx = indexOfView(view);
    if (idx < 0 || idx != m_currentTabIndex || !m_statusLabel || m_tabs[idx].isLoading)
        return;

    switch (report.status)
    {
    case CalmModeController::Status::Applied:
    case CalmModeController::Status::AlreadyApplied:
        m_statusLabel->setStatusText(
            report.usedReaderFocus
                ? ztr("Document: Done — Calm Reader active")
                : ztr("Document: Done — Calm Mode active"));
        break;
    case CalmModeController::Status::ExcludedHost:
        m_statusLabel->setStatusText(ztr("Document: Done — Calm Mode skipped (excluded host)"));
        break;
    case CalmModeController::Status::SkippedBuiltIn:
        m_statusLabel->setStatusText(ztr("Document: Done — Calm Mode skipped (built-in page)"));
        break;
    case CalmModeController::Status::SkippedJavaScript:
        m_statusLabel->setStatusText(ztr("Document: Done — Calm Mode skipped (JavaScript page)"));
        break;
    case CalmModeController::Status::SkippedWebApp:
        m_statusLabel->setStatusText(ztr("Document: Done — Calm Mode skipped (interactive web app)"));
        break;
    case CalmModeController::Status::Disabled:
        m_statusLabel->setStatusText(ztr("Document: Done"));
        break;
    case CalmModeController::Status::Error:
        m_statusLabel->setStatusText(ztr("Document: Done"));
        break;
    }
}

void NetzacWindow::onTabUrlChanged(NetzacWebView *view, const QUrl &qurl)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    BrowserTab &tab = m_tabs[idx];

    QString urlStr = qurl.toString();
    if ((tab.showingBuiltin || tab.loadingErrorPage) && (urlStr == QLatin1String("https://localhost/") || urlStr == QLatin1String("qrc:///terminal/terminal.html") || urlStr == QLatin1String("about:blank") || urlStr.startsWith(QLatin1String("data:"))))
    {
        urlStr = tab.currentUrl;
    }
    else if (tab.loadingErrorPage && urlStr == tab.currentUrl)
    {
        urlStr = tab.currentUrl;
    }
    else if (urlStr.startsWith(QLatin1String("data:")) || urlStr == QLatin1String("about:blank"))
    {
        urlStr = tab.currentUrl;
    }
    else
    {
        const QString prevOrigin = NetzacPreferences::normalizePermissionOrigin(QUrl(tab.currentUrl));
        const QString nextOrigin = NetzacPreferences::normalizePermissionOrigin(QUrl(urlStr));
        if (prevOrigin != nextOrigin)
            tab.oncePermissions.clear();
        if (tab.showingTerminal)
        {
            tab.showingTerminal = false;
            detachTerminalFromPage(tab.page, tab.view, &tab.terminalBridge);
        }
        tab.showingBuiltin = false;
        tab.showingErrorPage = false;
        tab.currentUrl = urlStr;
    }

    m_tabBar->setTabUrl(idx, urlStr);
    if (!isPrivateWindow())
    {
        if (!urlStr.isEmpty())
        {
            m_visitedUrls.removeAll(urlStr);
            m_visitedUrls.prepend(urlStr);
            m_urlBar->recordUrl(urlStr);
        }
        HistoryStorage::recordVisit(m_history, urlStr, view->title());
        if (!m_popupOpts.isPopup && idx == m_currentTabIndex)
            NetzacPreferences::saveLastUrl(urlStr);
    }

    if (idx == m_currentTabIndex)
    {
        if (!m_urlBar->hasInputFocus())
            m_urlBar->setText(urlStr);
        const bool isWeb = urlStr.startsWith(QLatin1String("http://")) || urlStr.startsWith(QLatin1String("https://"));
        m_locationLabel->setText(isWeb ? ztr("Netsite:") : ztr("Location:"));
        const bool isHttps = urlStr.startsWith(QLatin1String("https://"));
        m_statusSecurity->setIconName(isHttps ? QStringLiteral("security_locked") : QStringLiteral("security_open"));
        updateNavStates();
    }

    if (!isPrivateWindow() && m_prefs.rememberPasswords && m_prefs.enableJavaScript && !tab.showingBuiltin)
    {
        const QUrl parsed(urlStr);
        const QString scheme = parsed.scheme().toLower();
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https"))
        {
            QPointer<NetzacWebPage> pagePtr(tab.page);
            QTimer::singleShot(350, this, [this, pagePtr, parsed]()
                               {
                if (pagePtr)
                    installPasswordHelpers(pagePtr, parsed); });
        }
    }
}

void NetzacWindow::onTabTitleChanged(NetzacWebView *view, const QString &title)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    QString effectiveTitle = title;
    if (m_tabs[idx].showingTerminal && (effectiveTitle.isEmpty() || effectiveTitle == QLatin1String("Terminal")))
    {
        effectiveTitle = ztr("Terminal");
    }
    m_tabs[idx].title = effectiveTitle;
    m_tabBar->setTabTitle(idx, effectiveTitle.isEmpty() ? m_tabs[idx].currentUrl : effectiveTitle);

    if (!effectiveTitle.isEmpty() && !isPrivateWindow())
        HistoryStorage::recordVisit(m_history, m_tabs[idx].currentUrl, effectiveTitle);

    if (idx == m_currentTabIndex)
    {
        if (isPrivateWindow())
        {
            if (!effectiveTitle.isEmpty())
                setWindowTitle(ztr("Netzac (Private): %1").arg(effectiveTitle));
            else
                setWindowTitle(ztr("Netzac (Private)"));
        }
        else
        {
            if (!effectiveTitle.isEmpty())
                setWindowTitle(ztr("Netzac: %1").arg(effectiveTitle));
            else
                setWindowTitle(ztr("Netzac"));
        }
    }
}

void NetzacWindow::onTabIconChanged(NetzacWebView *view, const QIcon &icon)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    BrowserTab &tab = m_tabs[idx];
    if (tab.showingTerminal)
        tab.icon = QIcon(makeMiniIcon(QStringLiteral("terminal"), 14));
    else if (tab.showingBuiltin || tab.showingErrorPage)
        tab.icon = icon.isNull() ? builtinFaviconIcon() : icon;
    else
        tab.icon = icon;
    m_tabBar->setTabIcon(idx, tab.icon);
    if (idx == m_currentTabIndex)
        syncLocationBarIcon();
}

void NetzacWindow::onTabLoadStarted(NetzacWebView *view)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    m_tabs[idx].isLoading = true;
    m_tabs[idx].loadProgress = 0;
    m_tabBar->setTabLoading(idx, true);

    if (idx == m_currentTabIndex)
    {
        m_throbber->setLoading(true);
        m_progressBar->setIndeterminate(true);
        m_progressBar->setValue(0);
        m_statusLabel->setStatusText(ztr("Connecting to %1...").arg(m_tabs[idx].currentUrl));
        updateNavStates();
    }
}

void NetzacWindow::onTabLoadProgress(NetzacWebView *view, int progress)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    m_tabs[idx].loadProgress = progress;

    if (idx == m_currentTabIndex)
    {
        if (progress > 0 && progress < 100)
        {
            m_progressBar->setIndeterminate(false);
            m_progressBar->setValue(progress);
            m_statusLabel->setStatusText(ztr("Loading: %1%").arg(progress));
        }
        else if (progress >= 100)
        {
            m_progressBar->setIndeterminate(false);
            m_progressBar->setValue(100);
            m_statusLabel->setStatusText(ztr("Document: Done"));
        }
    }
}

void NetzacWindow::onTabLoadFinished(NetzacWebView *view, bool ok)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    m_tabs[idx].isLoading = false;
    m_tabs[idx].loadProgress = 0;
    m_tabBar->setTabLoading(idx, false);

    if (ok && !isPrivateWindow())
    {
        HistoryStorage::recordVisit(m_history, m_tabs[idx].currentUrl, view->title());
        HistoryStorage::save(m_history);
        if (m_prefs.rememberPasswords && m_prefs.enableJavaScript && !m_tabs[idx].showingBuiltin && !m_tabs[idx].showingErrorPage)
        {
            installPasswordHelpers(m_tabs[idx].page, QUrl(m_tabs[idx].currentUrl));
        }
    }

    if (idx == m_currentTabIndex)
    {
        m_throbber->setLoading(false);
        m_progressBar->setIndeterminate(false);
        m_progressBar->setValue(0);
        m_statusLabel->setStatusText(ok ? ztr("Document: Done") : ztr("Transfer interrupted"));
        updateNavStates();
    }
    if (!m_initialChromeFlushDone)
    {
        m_initialChromeFlushDone = true;
        QTimer::singleShot(0, this, &NetzacWindow::refreshChromeBackingStore);
    }
}

void NetzacWindow::onTabLoadingChanged(NetzacWebView *view, const QWebEngineLoadingInfo &info)
{
    const int idx = indexOfView(view);
    if (idx < 0)
        return;
    BrowserTab &tab = m_tabs[idx];

    const auto status = info.status();
    if (status == QWebEngineLoadingInfo::LoadStartedStatus)
    {
        if (!tab.loadingErrorPage)
            tab.showingErrorPage = false;
        return;
    }
    if (status == QWebEngineLoadingInfo::LoadStoppedStatus)
        return;

    if (tab.loadingErrorPage)
    {
        if (status == QWebEngineLoadingInfo::LoadSucceededStatus || status == QWebEngineLoadingInfo::LoadFailedStatus)
        {
            tab.loadingErrorPage = false;
        }
        return;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (info.isDownload())
        return;
#endif

    const QUrl targetUrl = info.url();
    const QString scheme = targetUrl.scheme().toLower();
    if (!targetUrl.isValid() || scheme.isEmpty() || scheme == QLatin1String("data") || scheme == QLatin1String("qrc") || scheme == QLatin1String("about"))
    {
        return;
    }

    if (status == QWebEngineLoadingInfo::LoadFailedStatus)
    {
        if (info.errorDomain() == QWebEngineLoadingInfo::NoErrorDomain || info.errorCode() == -3)
            return;
        if (info.errorDomain() != QWebEngineLoadingInfo::HttpStatusCodeDomain)
        {
            showErrorPage(&tab, targetUrl, info.errorCode(), info.errorString());
            return;
        }
    }

    if ((status == QWebEngineLoadingInfo::LoadSucceededStatus || status == QWebEngineLoadingInfo::LoadFailedStatus) && info.errorDomain() == QWebEngineLoadingInfo::HttpStatusCodeDomain)
    {
        const int code = info.errorCode();
        if (code < 400)
            return;
        // Match Chrome behavior: only show Netzac's error page when the server
        // returned an empty response with no custom error document of its own.
        const QString errStr = info.errorString();
        QPointer<NetzacWebView> viewPtr(view);
        tab.page->runJavaScript(
            QStringLiteral(
                "(function(){"
                "var b = document.body;"
                "if (!b) return true;"
                "var txt = (b.innerText || b.textContent || '').replace(/\\s+/g, '');"
                "if (txt.length > 0) return false;"
                "return !b.querySelector('img,svg,canvas,video,iframe,form,input,button,object,embed');"
                "})()"),
            QWebEngineScript::ApplicationWorld,
            [this, viewPtr, targetUrl, code, errStr](const QVariant &result)
            {
                if (!viewPtr)
                    return;
                const int curIdx = indexOfView(viewPtr.data());
                if (curIdx < 0)
                    return;
                BrowserTab &curTab = m_tabs[curIdx];
                if (curTab.showingBuiltin || curTab.showingErrorPage || curTab.loadingErrorPage)
                    return;
                if (curTab.view->url() != targetUrl && curTab.currentUrl != targetUrl.toString())
                    return;
                if (!result.isValid() || result.toBool())
                    showErrorPage(&curTab, targetUrl, code, errStr);
            });
    }
}

void NetzacWindow::showErrorPage(
    BrowserTab *tab,
    const QUrl &failedUrl,
    int errorCode,
    const QString &errorString)
{
    if (!tab || !tab->view || !tab->page)
        return;

    QString resFile = QStringLiteral("error-generic.html");
    if (errorCode == 401)
        resFile = QStringLiteral("error-401.html");
    else if (errorCode == 403)
        resFile = QStringLiteral("error-403.html");
    else if (errorCode == 404)
        resFile = QStringLiteral("error-404.html");
    else if (errorCode == 500)
        resFile = QStringLiteral("error-500.html");

    QString html = loadLocalizedHtmlResource(resFile);
    if (html.isEmpty())
        return;

    const QString urlText = failedUrl.toString();
    const QString scheme = failedUrl.scheme().toLower();
    const bool retryable = (scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("file") || scheme == QLatin1String("chrome"));
    const QString retryHref = retryable ? urlText : QStringLiteral("#");
    const QString codeText = (errorCode != 0) ? QString::number(errorCode) : QStringLiteral("-");
    const QString detailText = errorString.trimmed().isEmpty() ? codeText : errorString.trimmed();

    html.replace(QStringLiteral("__URL__"), urlText.toHtmlEscaped());
    html.replace(QStringLiteral("__RETRY_HREF__"), retryHref.toHtmlEscaped());
    html.replace(QStringLiteral("__ERROR_CODE__"), codeText.toHtmlEscaped());
    html.replace(QStringLiteral("__ERROR_TEXT__"), detailText.toHtmlEscaped());
    html = resolveInternalHtmlAssets(html);

    tab->showingBuiltin = false;
    tab->showingErrorPage = true;
    tab->loadingErrorPage = true;
    tab->page->setBuiltInPage(true);
    tab->currentUrl = urlText;
    tab->icon = builtinFaviconIcon();

    const int idx = indexOfView(tab->view);
    if (idx >= 0)
    {
        m_tabBar->setTabIcon(idx, tab->icon);
        m_tabBar->setTabUrl(idx, urlText);
    }
    if (tab == currentTab())
    {
        if (!m_urlBar->hasInputFocus())
            m_urlBar->setText(urlText);
        syncLocationBarIcon();
    }

    tab->view->setHtml(html, failedUrl);
}

void NetzacWindow::onTabLinkHovered(NetzacWebView *view, const QString &url)
{
    const int idx = indexOfView(view);
    if (idx < 0 || idx != m_currentTabIndex)
        return;
    if (!url.isEmpty())
        m_statusLabel->setStatusText(url);
    else if (!m_tabs[idx].isLoading)
        m_statusLabel->setStatusText(
            (m_tabs[idx].calm && m_tabs[idx].calm->isAppliedOnCurrentPage())
                ? ztr("Document: Done — Calm Mode active")
                : ztr("Document: Done"));
}

QWebEngineView *NetzacWindow::createBrowserWindow(NetzacWebView * /*opener*/, QWebEnginePage::WebWindowType type)
{
    PopupOptions opts;
    opts.isPopup = (type == QWebEnginePage::WebDialog);
    opts.hideToolbar = opts.isPopup;
    if (opts.isPopup)
    {
        auto *win = new NetzacWindow(QString(), nullptr, false, opts, m_privateProfile);
        win->setAttribute(Qt::WA_DeleteOnClose);
        if (CalmModeController *c = calmController())
            win->setCalmModeEnabled(c->isEnabled());
        win->show();
        win->raise();
        win->activateWindow();
        return win->webView();
    }

    if (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && !m_popupOpts.isPopup)
    {
        const bool switchTo = (type != QWebEnginePage::WebBrowserBackgroundTab);
        const int idx = createTabInternal(QString(), switchTo, false);
        return m_tabs[idx].view;
    }

    auto *win = new NetzacWindow(QString(), nullptr, false, PopupOptions(), m_privateProfile);
    win->setAttribute(Qt::WA_DeleteOnClose);
    if (CalmModeController *c = calmController())
        win->setCalmModeEnabled(c->isEnabled());
    win->show();
    win->raise();
    win->activateWindow();
    return win->webView();
}

void NetzacWindow::showWebContextMenu(const WebContextMenuData &data)
{
    NetzacWebView *view = webView();
    NetzacWebPage *page = webPage();
    if (!view || !page)
        return;

    const BrowserTab *curTab = currentTab();
    if (curTab && curTab->showingTerminal)
    {
        showTerminalContextMenu(view, data.globalPos, false);
        return;
    }

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose, true);
    menu->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));

    if (data.linkUrl.isValid())
    {
        const QString linkStr = data.linkUrl.toString();
        if (m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs && !m_popupOpts.isPopup)
        {
            QAction *openTabAct = menu->addAction(ztr("Open Link in New Tab"));
            connect(openTabAct, &QAction::triggered, this, [this, linkStr]()
                    { newTab(linkStr, true); });
        }
        QAction *openWin = menu->addAction(ztr("Open Link in New Window"));
        connect(openWin, &QAction::triggered, this, [this, linkStr]()
                {
            auto *win = new NetzacWindow(linkStr, nullptr, true, PopupOptions(), m_privateProfile);
            win->setAttribute(Qt::WA_DeleteOnClose);
            win->show(); });
        QAction *copyLink = menu->addAction(ztr("Copy Link Location"));
        connect(copyLink, &QAction::triggered, this, [linkStr]()
                {
            if (QClipboard *cb = QApplication::clipboard())
                cb->setText(linkStr); });
        QAction *bmLink = menu->addAction(ztr("Add Bookmark for Link"));
        connect(bmLink, &QAction::triggered, this, [this, linkStr]()
                {
            bool exists = false;
            for (const auto &entry : m_bookmarks) {
                if (entry.second == linkStr) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                m_bookmarks.append({linkStr, linkStr});
                BookmarkStorage::save(m_bookmarks);
            }
            m_statusLabel->setStatusText(ztr("Bookmarked: %1").arg(linkStr)); });
        menu->addSeparator();
    }

    if (data.mediaType == QWebEngineContextMenuRequest::MediaTypeImage && data.mediaUrl.isValid())
    {
        const QUrl mediaUrl = data.mediaUrl;
        const QString mediaStr = mediaUrl.toString();
        QAction *viewImg = menu->addAction(ztr("View Image"));
        connect(viewImg, &QAction::triggered, this, [this, mediaStr]()
                { navigateTo(mediaStr); });
        QAction *copyImg = menu->addAction(ztr("Copy Image Location"));
        connect(copyImg, &QAction::triggered, this, [mediaStr]()
                {
            if (QClipboard *cb = QApplication::clipboard())
                cb->setText(mediaStr); });
        QAction *saveImg = menu->addAction(ztr("Save Image As..."));
        connect(saveImg, &QAction::triggered, this, [page, mediaUrl]()
                { page->download(mediaUrl); });
        menu->addSeparator();
    }

    if (data.isContentEditable)
    {
        QAction *undoAct = menu->addAction(ztr("Undo"));
        connect(undoAct, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::Undo); });
        QAction *cutAct = menu->addAction(ztr("Cut"));
        connect(cutAct, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::Cut); });
        QAction *copyAct = menu->addAction(ztr("Copy"));
        connect(copyAct, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::Copy); });
        QAction *pasteAct = menu->addAction(ztr("Paste"));
        connect(pasteAct, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::Paste); });
        QAction *selAllAct = menu->addAction(ztr("Select All"));
        connect(selAllAct, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::SelectAll); });
        menu->addSeparator();
    }
    else if (!data.selectedText.isEmpty())
    {
        QAction *copySel = menu->addAction(ztr("Copy"));
        connect(copySel, &QAction::triggered, this, [page]()
                { page->triggerAction(QWebEnginePage::Copy); });
        menu->addSeparator();
    }

    QAction *backAct = menu->addAction(ztr("Back"));
    backAct->setEnabled(view->history()->canGoBack());
    connect(backAct, &QAction::triggered, view, &QWebEngineView::back);

    QAction *fwdAct = menu->addAction(ztr("Forward"));
    fwdAct->setEnabled(view->history()->canGoForward());
    connect(fwdAct, &QAction::triggered, view, &QWebEngineView::forward);

    QAction *reloadAct = menu->addAction(ztr("Reload"));
    connect(reloadAct, &QAction::triggered, this, &NetzacWindow::reloadCurrentTab);

    QAction *stopAct = menu->addAction(ztr("Stop"));
    const BrowserTab *tab = currentTab();
    stopAct->setEnabled(tab && tab->isLoading);
    connect(stopAct, &QAction::triggered, view, &QWebEngineView::stop);

    menu->addSeparator();
    if (m_prefs.rememberPasswords && PasswordStorage::isAvailable())
    {
        const BrowserTab *cur = currentTab();
        const QUrl curUrl = cur ? QUrl(cur->currentUrl) : QUrl();
        const QString scheme = curUrl.scheme().toLower();
        if (cur && !cur->showingBuiltin && (scheme == QLatin1String("http") || scheme == QLatin1String("https")) && !curUrl.host().isEmpty())
        {
            const QVector<PasswordStorage::Credential> saved =
                PasswordStorage::lookupCredentials(curUrl.host());
            if (!saved.isEmpty())
            {
                if (saved.size() == 1)
                {
                    const PasswordStorage::Credential cred = saved.first();
                    QAction *fillAct = menu->addAction(
                        ztr("Fill Saved Password (%1)").arg(cred.username));
                    connect(fillAct, &QAction::triggered, this, [this, page, cred]()
                            { fillCredentialInPage(page, cred.username, cred.password); });
                }
                else
                {
                    QMenu *fillMenu = menu->addMenu(ztr("Fill Saved Password"));
                    fillMenu->setFont(menu->font());
                    for (const PasswordStorage::Credential &cred : saved)
                    {
                        QAction *fillAct = fillMenu->addAction(cred.username);
                        connect(fillAct, &QAction::triggered, this, [this, page, cred]()
                                { fillCredentialInPage(page, cred.username, cred.password); });
                    }
                }
                menu->addSeparator();
            }
        }
    }
    QAction *bmPage = menu->addAction(ztr("Add Bookmark"));
    connect(bmPage, &QAction::triggered, this, &NetzacWindow::addCurrentBookmark);
    QAction *saveAs = menu->addAction(ztr("Save As..."));
    connect(saveAs, &QAction::triggered, this, &NetzacWindow::savePage);
    QAction *srcAct = menu->addAction(ztr("Page Source"));
    connect(srcAct, &QAction::triggered, this, &NetzacWindow::viewPageSource);
    QAction *infoAct = menu->addAction(ztr("Page Info"));
    connect(infoAct, &QAction::triggered, this, &NetzacWindow::showPageInfo);
    QAction *inspectAct = menu->addAction(ztr("Inspect"));
    connect(inspectAct, &QAction::triggered, this, [this]()
            { openDevTools(true); });

    menu->popup(data.globalPos);
}

void NetzacWindow::updateNavStates()
{
    const BrowserTab *tab = currentTab();
    QWebEngineHistory *hist = (tab && tab->view) ? tab->view->history() : nullptr;
    const bool loading = tab && tab->isLoading;
    m_btnBack->setEnabled(hist && hist->canGoBack());
    m_btnForward->setEnabled(hist && hist->canGoForward());
    m_btnStop->setEnabled(loading);
    if (m_actStopMenu)
        m_actStopMenu->setEnabled(loading);
}

void NetzacWindow::navigateTo(const QString &url)
{
    navigateTab(currentTab(), url);
}

void NetzacWindow::navigateTab(BrowserTab *tab, const QString &url)
{
    if (!tab || !tab->view || !tab->page)
        return;

    QString raw = url.trimmed();
    if (raw.isEmpty())
        return;
    if (raw.startsWith(QLatin1String("about:"), Qt::CaseInsensitive))
    {
        loadBuiltinAbout(tab, raw.toLower());
        return;
    }
    const bool hasKnownScheme =
        raw.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("file://"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("chrome://"), Qt::CaseInsensitive);
    if (!hasKnownScheme)
    {
        const bool isLocalhost = raw.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0 || raw.startsWith(QLatin1String("localhost/"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("localhost:"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("localhost?"), Qt::CaseInsensitive) || raw.startsWith(QLatin1String("localhost#"), Qt::CaseInsensitive);
        if (raw.contains(QLatin1Char(' ')) || (!raw.contains(QLatin1Char('.')) && !raw.contains(QLatin1Char(':')) && !isLocalhost))
        {
            raw = m_prefs.searchUrlFor(raw);
        }
        else
        {
            raw = prependDefaultScheme(raw);
        }
    }
    const QUrl targetUrl(raw);
    if (tab->showingTerminal)
    {
        tab->showingTerminal = false;
        detachTerminalFromPage(tab->page, tab->view, &tab->terminalBridge);
    }
    tab->showingBuiltin = false;
    tab->showingErrorPage = false;
    tab->loadingErrorPage = false;
    tab->page->setBuiltInPage(false);
    tab->currentUrl = targetUrl.isValid() ? targetUrl.toString() : raw;
    const int idx = indexOfView(tab->view);
    if (idx >= 0)
        m_tabBar->setTabUrl(idx, tab->currentUrl);
    if (tab == currentTab())
    {
        m_urlBar->setText(tab->currentUrl);
        const bool isWeb = tab->currentUrl.startsWith(QLatin1String("http://")) || tab->currentUrl.startsWith(QLatin1String("https://"));
        m_locationLabel->setText(isWeb ? ztr("Netsite:") : ztr("Location:"));
        const bool isHttps = tab->currentUrl.startsWith(QLatin1String("https://"));
        m_statusSecurity->setIconName(isHttps ? QStringLiteral("security_locked") : QStringLiteral("security_open"));
    }
    tab->view->setUrl(targetUrl);
}

void NetzacWindow::buildNavHistoryMenu(QMenu &menu, bool back)
{
    NetzacWebView *view = webView();
    if (!view)
        return;
    QWebEngineHistory *hist = view->history();
    const QList<QWebEngineHistoryItem> items = back ? hist->backItems(15) : hist->forwardItems(15);
    if (back)
    {
        for (int i = int(items.size()) - 1; i >= 0; --i)
        {
            const QWebEngineHistoryItem &item = items.at(i);
            QString label = item.title().isEmpty() ? item.url().toString() : item.title();
            if (label.size() > 48)
                label = label.left(45) + QStringLiteral("...");
            QAction *act = menu.addAction(label);
            act->setToolTip(item.url().toString());
            connect(act, &QAction::triggered, this, [hist, item]()
                    { hist->goToItem(item); });
        }
    }
    else
    {
        for (const QWebEngineHistoryItem &item : items)
        {
            QString label = item.title().isEmpty() ? item.url().toString() : item.title();
            if (label.size() > 48)
                label = label.left(45) + QStringLiteral("...");
            QAction *act = menu.addAction(label);
            act->setToolTip(item.url().toString());
            connect(act, &QAction::triggered, this, [hist, item]()
                    { hist->goToItem(item); });
        }
    }
}

void NetzacWindow::buildCalmModeMenu(QMenu &menu)
{
    auto *group = new QActionGroup(&menu);
    group->setExclusive(true);

    QAction *calmAct = menu.addAction(ztr("Calm Mode"));
    calmAct->setCheckable(true);
    calmAct->setChecked(m_prefs.calm.layoutMode == CalmLayoutMode::CleanPage);
    group->addAction(calmAct);
    connect(calmAct, &QAction::triggered, this, [this]()
            { selectCalmLayoutMode(CalmLayoutMode::CleanPage); });

    QAction *readerAct = menu.addAction(ztr("Reader Mode"));
    readerAct->setCheckable(true);
    readerAct->setChecked(m_prefs.calm.layoutMode == CalmLayoutMode::ReaderFocus);
    group->addAction(readerAct);
    connect(readerAct, &QAction::triggered, this, [this]()
            { selectCalmLayoutMode(CalmLayoutMode::ReaderFocus); });
}

void NetzacWindow::selectCalmLayoutMode(CalmLayoutMode mode)
{
    if (m_prefs.calm.layoutMode != mode)
    {
        m_prefs.calm.layoutMode = mode;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs);
    }
    if (CalmModeController *c = calmController())
    {
        if (!c->isEnabled())
            c->setEnabled(true);
    }
}

void NetzacWindow::loadBuiltinAbout(BrowserTab *tab, const QString &aboutUrlInput)
{
    if (!tab || !tab->view || !tab->page)
        return;

    QString aboutUrl = aboutUrlInput;
    if (aboutUrl == QLatin1String("about:netscape"))
        aboutUrl = QStringLiteral("about:navigator");

    if (tab->showingTerminal && aboutUrl != QLatin1String("about:terminal"))
    {
        tab->showingTerminal = false;
        detachTerminalFromPage(tab->page, tab->view, &tab->terminalBridge);
    }

    tab->showingBuiltin = true;
    tab->showingErrorPage = false;
    tab->loadingErrorPage = false;
    tab->page->setBuiltInPage(true);
    tab->currentUrl = aboutUrl;
    tab->icon = builtinFaviconIcon();
    const int curIdx = indexOfView(tab->view);
    if (curIdx >= 0)
        m_tabBar->setTabIcon(curIdx, tab->icon);
    if (tab == currentTab())
    {
        m_urlBar->setText(aboutUrl);
        m_locationLabel->setText(ztr("Location:"));
        m_statusSecurity->setIconName(QStringLiteral("security_open"));
        syncLocationBarIcon();
    }

    if (aboutUrl == QLatin1String("about:terminal"))
    {
        const QString title = ztr("Terminal");
        tab->showingTerminal = true;
        tab->title = title;
        tab->icon = QIcon(makeMiniIcon(QStringLiteral("terminal"), 14));
        attachTerminalToPage(tab->page, tab->view, &tab->terminalBridge);
        const int idx = indexOfView(tab->view);
        if (idx >= 0)
        {
            m_tabBar->setTabTitle(idx, title);
            m_tabBar->setTabUrl(idx, aboutUrl);
            m_tabBar->setTabIcon(idx, tab->icon);
        }
        if (tab == currentTab())
        {
            setWindowTitle(
                isPrivateWindow()
                    ? ztr("Netzac (Private): %1").arg(title)
                    : ztr("Netzac: %1").arg(title));
            syncLocationBarIcon();
        }
        tab->view->setUrl(QUrl(QStringLiteral("qrc:///terminal/terminal.html")));
        return;
    }

    if (aboutUrl == QLatin1String("about:navigator") || aboutUrl == QLatin1String("about:netzac"))
    {
        const QString title = QStringLiteral("NetZac");
        tab->title = title;
        const int idx = indexOfView(tab->view);
        if (idx >= 0)
        {
            m_tabBar->setTabTitle(idx, title);
            m_tabBar->setTabUrl(idx, aboutUrl);
        }
        if (tab == currentTab())
        {
            setWindowTitle(
                isPrivateWindow()
                    ? ztr("Netzac (Private): %1").arg(title)
                    : ztr("Netzac: %1").arg(title));
        }
        const auto searchForm = m_prefs.searchEngineForm();
        tab->view->setHtml(
            navigatorStartHtmlPage(
                title,
                ztr("Search with %1...").arg(searchForm.displayName),
                ztr("Search"),
                searchForm.actionUrl,
                searchForm.queryParam),
            QUrl(QStringLiteral("https://localhost/")));
        return;
    }

    QString title;
    QString subtitle;
    QString body;

    if (aboutUrl == QLatin1String("about:welcome"))
    {
        title = ztr("Welcome to Netzac");
        subtitle = QStringLiteral("Netzac Navigator 1.0");
        body = loadLocalizedHtmlResource(QStringLiteral("welcome.html"));
    }
    else if (aboutUrl == QLatin1String("about:mail"))
    {
        title = ztr("Netzac - Mail");
        subtitle = ztr("Navigator Mail Quick Link");
        body = loadLocalizedHtmlResource(QStringLiteral("mail-quick-link.html"));
    }
    else if (aboutUrl == QLatin1String("about:chat") || aboutUrl == QLatin1String("about:news"))
    {
        aboutUrl = QStringLiteral("about:chat");
        tab->currentUrl = aboutUrl;
        if (tab == currentTab())
            m_urlBar->setText(aboutUrl);
        title = ztr("Netzac - Chat");
        subtitle = ztr("Navigator Chat Quick Link");
        body = loadLocalizedHtmlResource(QStringLiteral("chat-quick-link.html"));
    }
    else if (aboutUrl == QLatin1String("about:git") || aboutUrl == QLatin1String("about:composer"))
    {
        aboutUrl = QStringLiteral("about:git");
        tab->currentUrl = aboutUrl;
        if (tab == currentTab())
            m_urlBar->setText(aboutUrl);
        title = ztr("Netzac - Git");
        subtitle = ztr("Navigator Git Quick Link");
        body = loadLocalizedHtmlResource(QStringLiteral("git-quick-link.html"));
    }
    else if (aboutUrl == QLatin1String("about:help"))
    {
        title = ztr("Netzac Navigator Help");
        subtitle = ztr("Keyboard Shortcuts &amp; Toolbar Guide");
        body = loadLocalizedHtmlResource(QStringLiteral("keyboard-shortcuts.html"));
    }
    else
    {
        title = ztr("About Netzac");
        subtitle = aboutUrl;
        body = loadLocalizedHtmlResource(QStringLiteral("unknown-location.html"));
    }

    tab->title = title;
    const int idx = indexOfView(tab->view);
    if (idx >= 0)
    {
        m_tabBar->setTabTitle(idx, title);
        m_tabBar->setTabUrl(idx, aboutUrl);
    }
    if (tab == currentTab())
    {
        setWindowTitle(
            isPrivateWindow()
                ? ztr("Netzac (Private): %1").arg(title)
                : ztr("Netzac: %1").arg(title));
    }
    tab->view->setHtml(retroHtmlPage(title, subtitle, body), QUrl(QStringLiteral("https://localhost/")));
}

void NetzacWindow::attachTerminalToPage(
    NetzacWebPage *page,
    NetzacWebView *view,
    QPointer<TerminalBridge> *outBridge)
{
    if (!page || !view)
        return;

    detachTerminalFromPage(page, view, outBridge);

    page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    page->settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    page->setBackgroundColor(QColor(QStringLiteral("#0c0c0c")));
    view->setTerminalMode(true);

    auto *channel = new QWebChannel(page);
    auto *bridge = new TerminalBridge(m_prefs.terminal, channel);
    channel->registerObject(QStringLiteral("terminalBackend"), bridge);
    page->setWebChannel(channel);
    if (outBridge)
        *outBridge = bridge;
}

void NetzacWindow::detachTerminalFromPage(
    NetzacWebPage *page,
    NetzacWebView *view,
    QPointer<TerminalBridge> *bridgeSlot)
{
    if (bridgeSlot && !bridgeSlot->isNull())
    {
        (*bridgeSlot)->stopSession();
        (*bridgeSlot)->deleteLater();
        bridgeSlot->clear();
    }
    if (page)
    {
        if (QWebChannel *oldChannel = page->webChannel())
        {
            page->setWebChannel(nullptr);
            oldChannel->deleteLater();
        }
        page->setBackgroundColor(Qt::white);
        page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, m_prefs.enableJavaScript);
    }
    if (view)
        view->setTerminalMode(false);
}

void NetzacWindow::loadTerminalInSitesSidebar()
{
    if (!m_sitesSidebarView)
        return;
    auto *sbPage = qobject_cast<NetzacWebPage *>(m_sitesSidebarView->page());
    if (!sbPage)
        return;

    m_sitesSidebarShowingTerminal = true;
    sbPage->setBuiltInPage(true);
    attachTerminalToPage(sbPage, m_sitesSidebarView, &m_sitesSidebarTerminalBridge);
    m_sitesSidebarView->setUrl(QUrl(QStringLiteral("qrc:///terminal/terminal.html")));
}

void NetzacWindow::applyTerminalSettingsToAll(const TerminalSettings &settings, bool restartIfShellChanged)
{
    for (const BrowserTab &tab : m_tabs)
    {
        if (!tab.terminalBridge.isNull())
            tab.terminalBridge->applySettings(settings, restartIfShellChanged);
    }
    if (!m_sitesSidebarTerminalBridge.isNull())
        m_sitesSidebarTerminalBridge->applySettings(settings, restartIfShellChanged);
}

void NetzacWindow::showTerminalContextMenu(NetzacWebView *view, const QPoint &globalPos, bool isSitesSidebar)
{
    if (!view)
        return;
    NetzacWebPage *page = qobject_cast<NetzacWebPage *>(view->page());
    if (!page)
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose, true);
    menu->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));

    QAction *copyAct = menu->addAction(ztr("Copy"));
    connect(copyAct, &QAction::triggered, this, [page]()
            { page->runJavaScript(QStringLiteral("if (window.__netzacTerminalCopy) window.__netzacTerminalCopy();")); });

    QAction *pasteAct = menu->addAction(ztr("Paste"));
    connect(pasteAct, &QAction::triggered, this, [page]()
            { page->runJavaScript(QStringLiteral("if (window.__netzacTerminalPaste) window.__netzacTerminalPaste();")); });

    QAction *selAllAct = menu->addAction(ztr("Select All"));
    connect(selAllAct, &QAction::triggered, this, [page]()
            { page->runJavaScript(QStringLiteral("if (window.__netzacTerminalSelectAll) window.__netzacTerminalSelectAll();")); });

    QAction *clearAct = menu->addAction(ztr("Clear"));
    connect(clearAct, &QAction::triggered, this, [page]()
            { page->runJavaScript(QStringLiteral("if (window.__netzacTerminalClear) window.__netzacTerminalClear();")); });

    menu->addSeparator();

    QAction *restartAct = menu->addAction(ztr("Restart Terminal"));
    connect(restartAct, &QAction::triggered, this, [this, view, isSitesSidebar]()
            {
        if (isSitesSidebar) {
            loadTerminalInSitesSidebar();
        } else {
            const int idx = indexOfView(view);
            if (idx >= 0)
                loadBuiltinAbout(&m_tabs[idx], QStringLiteral("about:terminal"));
        } });

    QAction *prefsAct = menu->addAction(ztr("Terminal Settings..."));
    connect(prefsAct, &QAction::triggered, this, [this]()
            { openPreferencesAtCategory(PreferencesDialog::kCategoryTerminal); });

    menu->popup(globalPos);
}

void NetzacWindow::showBookmarksPopup()
{
    QMenu menu(this);
    populateBookmarksMenu(&menu);
    menu.exec(m_btnBookmarks->mapToGlobal(QPoint(0, m_btnBookmarks->height())));
}

void NetzacWindow::addCurrentBookmark()
{
    const BrowserTab *tab = currentTab();
    if (!tab || !tab->view)
        return;
    const QString url = tab->currentUrl;
    const QString title = tab->view->title().isEmpty() ? url : tab->view->title();
    bool exists = false;
    for (const auto &entry : m_bookmarks)
    {
        if (entry.second == url)
        {
            exists = true;
            break;
        }
    }
    if (!exists)
    {
        m_bookmarks.append({title, url});
        BookmarkStorage::save(m_bookmarks);
    }
    m_statusLabel->setStatusText(ztr("Bookmarked: %1").arg(title));
}

void NetzacWindow::manageBookmarks()
{
    BookmarksDialog dlg(&m_bookmarks, m_prefs.personalToolbar, this);
    connect(&dlg, &BookmarksDialog::openRequested, this, &NetzacWindow::navigateTo);
    connect(&dlg, &BookmarksDialog::bookmarksModified, this, [this]()
            { BookmarkStorage::save(m_bookmarks); });
    dlg.exec();
}

void NetzacWindow::focusLocationBar()
{
    if (m_popupOpts.isPopup || !m_urlBar || m_urlBar->isReadOnly())
        return;
    if (m_locToolbar && m_locToolbar->isVisible())
    {
        m_locToolbar->setCollapsed(false);
        m_urlBar->focusAndSelect();
    }
}

void NetzacWindow::newWindow()
{
    auto *win = new NetzacWindow(QString(), nullptr, true, PopupOptions(), m_privateProfile);
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->show();
    win->raise();
    win->activateWindow();
}

void NetzacWindow::newPrivateWindow()
{
    std::shared_ptr<QWebEngineProfile> profile = createPrivateNetzacProfile();
    QObject::connect(
        profile.get(),
        &QWebEngineProfile::downloadRequested,
        QCoreApplication::instance(),
        [](QWebEngineDownloadRequest *download)
        {
            DownloadDialog::handleDownloadRequest(download);
        });
    auto *win = new NetzacWindow(QString(), nullptr, true, PopupOptions(), std::move(profile));
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->show();
    win->raise();
    win->activateWindow();
}

void NetzacWindow::setDevToolsDetached(bool detached)
{
    const bool changed = (m_devToolsDetached != detached);
    m_devToolsDetached = detached;
    if (changed && m_prefs.devToolsDetached != detached)
    {
        m_prefs.devToolsDetached = detached;
        m_prefs.save();
        PreferencesBus::instance()->broadcast(m_prefs);
    }

    if (detached && !m_devToolsWindow)
    {
        m_devToolsWindow = new QWidget(nullptr, Qt::Window);
        m_devToolsWindow->setWindowTitle(ztr("Developer Tools"));
        m_devToolsWindow->resize(920, 620);
        if (!windowIcon().isNull())
            m_devToolsWindow->setWindowIcon(windowIcon());
        if (isPrivateWindow())
        {
            m_devToolsWindow->setAutoFillBackground(true);
            m_devToolsWindow->setPalette(makePrivateWindowPalette(qApp->palette()));
        }

        auto *winLay = new QVBoxLayout(m_devToolsWindow);
        winLay->setContentsMargins(0, 0, 0, 0);
        winLay->setSpacing(0);

        auto *bar = new QWidget(m_devToolsWindow);
        auto *barLay = new QHBoxLayout(bar);
        barLay->setContentsMargins(6, 3, 6, 3);
        barLay->setSpacing(6);
        auto *title = new QLabel(ztr("Developer Tools"), bar);
        title->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 11, true));
        barLay->addWidget(title);
        barLay->addStretch(1);

        QPushButton *dockBtn = makeDialogButton(ztr("Dock"), false, bar);
        dockBtn->setFixedHeight(20);
        dockBtn->setMinimumWidth(68);
        connect(dockBtn, &QPushButton::clicked, this, [this]()
                { setDevToolsDetached(false); });
        barLay->addWidget(dockBtn);

        QPushButton *closeBtn = makeDialogButton(ztr("Close"), false, bar);
        closeBtn->setFixedHeight(20);
        closeBtn->setMinimumWidth(68);
        connect(closeBtn, &QPushButton::clicked, this, &NetzacWindow::closeDevTools);
        barLay->addWidget(closeBtn);

        winLay->addWidget(bar);
        m_devToolsWindow->installEventFilter(this);
    }

    QWidget *targetHost = (detached && m_devToolsWindow) ? m_devToolsWindow : m_devToolsPane;
    if (m_devToolsView && targetHost && m_devToolsView->parentWidget() != targetHost)
    {
        if (auto *oldLay = qobject_cast<QVBoxLayout *>(m_devToolsView->parentWidget()
                                                           ? m_devToolsView->parentWidget()->layout()
                                                           : nullptr))
        {
            oldLay->removeWidget(m_devToolsView);
        }
        m_devToolsView->setParent(targetHost);
        if (auto *newLay = qobject_cast<QVBoxLayout *>(targetHost->layout()))
            newLay->addWidget(m_devToolsView, 1);
        m_devToolsView->show();
    }

    if (m_devToolsTargetPage)
    {
        if (detached)
        {
            if (m_devToolsPane)
                m_devToolsPane->hide();
            if (m_devToolsWindow)
            {
                m_devToolsWindow->show();
                m_devToolsWindow->raise();
                m_devToolsWindow->activateWindow();
            }
        }
        else
        {
            if (m_devToolsWindow)
                m_devToolsWindow->hide();
            if (m_devToolsPane && m_viewportSplitter)
            {
                const bool wasHidden = !m_devToolsPane->isVisible();
                m_devToolsPane->show();
                if (wasHidden)
                {
                    const int totalH = qMax(360, m_viewportSplitter->height());
                    const int dtH = qMax(180, (totalH * 38) / 100);
                    m_viewportSplitter->setSizes({totalH - dtH, dtH});
                }
            }
        }
        if (m_devToolsView)
            m_devToolsView->setFocus();
    }
}

void NetzacWindow::openDevTools(bool inspectElement)
{
    BrowserTab *tab = currentTab();
    if (!tab || !tab->page || !m_devToolsPane || !m_viewportSplitter)
        return;

    if (m_devToolsDetached && !m_devToolsWindow)
        setDevToolsDetached(true);

    QWidget *host = (m_devToolsDetached && m_devToolsWindow) ? m_devToolsWindow : m_devToolsPane;
    if (!m_devToolsView)
    {
        m_devToolsView = new QWebEngineView(host);
        m_devToolsView->setMinimumHeight(140);
        auto *devPage = new QWebEnginePage(activeProfile(), m_devToolsView);
        m_devToolsView->setPage(devPage);
        if (auto *hostLay = qobject_cast<QVBoxLayout *>(host->layout()))
            hostLay->addWidget(m_devToolsView, 1);
    }
    else if (m_devToolsView->parentWidget() != host)
    {
        if (auto *oldLay = qobject_cast<QVBoxLayout *>(m_devToolsView->parentWidget()
                                                           ? m_devToolsView->parentWidget()->layout()
                                                           : nullptr))
        {
            oldLay->removeWidget(m_devToolsView);
        }
        m_devToolsView->setParent(host);
        if (auto *hostLay = qobject_cast<QVBoxLayout *>(host->layout()))
            hostLay->addWidget(m_devToolsView, 1);
        m_devToolsView->show();
    }

    if (m_devToolsTargetPage && m_devToolsTargetPage != tab->page)
        m_devToolsTargetPage->setDevToolsPage(nullptr);
    tab->page->setDevToolsPage(m_devToolsView->page());
    m_devToolsTargetPage = tab->page;

    if (m_devToolsDetached && m_devToolsWindow)
    {
        m_devToolsPane->hide();
        m_devToolsWindow->show();
        m_devToolsWindow->raise();
        m_devToolsWindow->activateWindow();
    }
    else
    {
        if (m_devToolsWindow)
            m_devToolsWindow->hide();
        const bool wasHidden = !m_devToolsPane->isVisible();
        m_devToolsPane->show();
        if (wasHidden)
        {
            const int totalH = qMax(360, m_viewportSplitter->height());
            const int dtH = qMax(180, (totalH * 38) / 100);
            m_viewportSplitter->setSizes({totalH - dtH, dtH});
        }
    }

    if (inspectElement)
        tab->page->triggerAction(QWebEnginePage::InspectElement);
    m_devToolsView->setFocus();
}

void NetzacWindow::closeDevTools()
{
    if (m_devToolsTargetPage)
    {
        m_devToolsTargetPage->setDevToolsPage(nullptr);
        m_devToolsTargetPage = nullptr;
    }
    if (m_devToolsPane)
        m_devToolsPane->hide();
    if (m_devToolsWindow)
        m_devToolsWindow->hide();
}

void NetzacWindow::openLocationDialog()
{
    PlatinumDialog dlg(this);
    dlg.setWindowTitle(ztr("Open Page"));
    dlg.setFixedWidth(400);

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(12, 12, 12, 12);
    lay->setSpacing(8);
    lay->addWidget(new QLabel(ztr("Type the Internet location (URL) or choose a local file:"), &dlg));

    const BrowserTab *tab = currentTab();
    auto *edit = new QLineEdit(tab ? tab->currentUrl : QString(), &dlg);
    edit->selectAll();
    lay->addWidget(edit);

    auto *row = new QHBoxLayout();
    QPushButton *chooseBtn = makeDialogButton(ztr("Choose File..."), false, &dlg);
    connect(chooseBtn, &QPushButton::clicked, &dlg, [&dlg, edit]()
            {
        const QString path = platinumOpenFileName(
            &dlg,
            ztr("Open Local HTML File"),
            QString(),
            ztr("HTML Files (*.html *.htm);;All Files (*)"));
        if (!path.isEmpty())
            edit->setText(QUrl::fromLocalFile(path).toString()); });
    QPushButton *cancelBtn = makeDialogButton(ztr("Cancel"), false, &dlg);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QPushButton *okBtn = makeDialogButton(ztr("OK"), true, &dlg);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    row->addWidget(chooseBtn);
    row->addStretch(1);
    row->addWidget(cancelBtn);
    row->addWidget(okBtn);
    lay->addLayout(row);

    if (dlg.exec() == QDialog::Accepted)
        navigateTo(edit->text());
}

void NetzacWindow::savePage()
{
    NetzacWebPage *page = webPage();
    if (!page)
        return;
    const QString path = platinumSaveFileName(
        this,
        ztr("Save Page As"),
        QStringLiteral("page.html"),
        ztr("HTML Files (*.html *.htm);;All Files (*)"));
    if (!path.isEmpty())
    {
        page->toHtml([this, path](const QString &htmlText)
                     { writeSavedHtml(path, stripNetzacInjectedHtml(htmlText)); });
    }
}

void NetzacWindow::writeSavedHtml(const QString &path, const QString &htmlText)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        PlatinumAlertDialog(ztr("Save Error"), f.errorString(), QStringLiteral("warning"), this).exec();
        return;
    }
    QTextStream out(&f);
    out << htmlText;
    f.close();
    m_statusLabel->setStatusText(ztr("Saved: %1").arg(path));
}

void NetzacWindow::savePageAsPdf()
{
    NetzacWebPage *page = webPage();
    if (!page)
        return;
    const QString path = platinumSaveFileName(
        this,
        ztr("Save Page as PDF"),
        QStringLiteral("netzac-page.pdf"),
        ztr("PDF Files (*.pdf)"));
    if (!path.isEmpty())
    {
        page->printToPdf(path);
        if (m_statusLabel)
            m_statusLabel->setStatusText(ztr("Saved PDF: %1").arg(path));
    }
}

void NetzacWindow::printPage()
{
    NetzacWebView *view = webView();
    if (!view)
        return;

    auto printer = std::make_shared<QPrinter>(QPrinter::HighResolution);
    QPrintDialog dlg(printer.get(), this);
    dlg.setWindowTitle(ztr("Print"));
    if (dlg.exec() != QDialog::Accepted)
        return;

    if (m_statusLabel)
        m_statusLabel->setStatusText(ztr("Printing page..."));

    auto conn = std::make_shared<QMetaObject::Connection>();
    QPointer<NetzacWindow> winPtr(this);
    *conn = connect(view, &QWebEngineView::printFinished, this,
                    [winPtr, printer, conn](bool ok)
                    {
                        QObject::disconnect(*conn);
                        if (winPtr && winPtr->m_statusLabel)
                        {
                            winPtr->m_statusLabel->setStatusText(
                                ok ? ztr("Page sent to printer") : ztr("Printing failed"));
                        }
                    });

    view->print(printer.get());
}

void NetzacWindow::showFindBar()
{
    m_findBar->show();
    m_findInput->setFocus();
    m_findInput->selectAll();
}

void NetzacWindow::hideFindBar()
{
    m_findBar->hide();
    if (NetzacWebView *view = webView())
        view->findText(QString());
}

void NetzacWindow::findNext()
{
    NetzacWebView *view = webView();
    if (!view)
        return;
    const QString query = m_findInput->text();
    if (!query.isEmpty())
    {
        m_lastSearch = query;
        view->findText(query);
    }
    else if (!m_lastSearch.isEmpty())
    {
        view->findText(m_lastSearch);
    }
}

void NetzacWindow::viewPageSource()
{
    const BrowserTab *tab = currentTab();
    if (!tab || !tab->page)
        return;
    const QString sourceUrl = tab->currentUrl;
    const QString pageTitle = (tab->view && !tab->view->title().isEmpty())
                                  ? tab->view->title()
                                  : ztr("(Untitled)");
    tab->page->toHtml([this, sourceUrl, pageTitle](const QString &sourceText)
                      {
        const QString cleanSource = stripNetzacInjectedHtml(sourceText);
        PageSourceDialog dlg(pageTitle, sourceUrl, cleanSource, this);
        connect(&dlg, &PageSourceDialog::sourceSaved, this, [this](const QString &path) {
            if (m_statusLabel)
                m_statusLabel->setStatusText(ztr("Saved: %1").arg(path));
        });
        dlg.exec(); });
}

void NetzacWindow::showPageInfo()
{
    const BrowserTab *tab = currentTab();
    if (!tab || !tab->view)
        return;
    const QString url = tab->currentUrl;
    const QString title = tab->view->title().isEmpty() ? ztr("(Untitled)") : tab->view->title();
    CertificateInfoDialog dlg(title, url, this);
    connect(&dlg, &CertificateInfoDialog::inspectRequested, this, [this]()
            { openDevTools(false); });
    dlg.exec();
}

void NetzacWindow::showHistoryDialog()
{
    PlatinumDialog dlg(this);
    dlg.setWindowTitle(ztr("History"));
    dlg.resize(560, 380);

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto *searchRow = new QHBoxLayout();
    searchRow->addWidget(new QLabel(ztr("Search:"), &dlg));
    auto *filterEdit = new QLineEdit(&dlg);
    filterEdit->setPlaceholderText(ztr("Filter by title or URL..."));
    filterEdit->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    searchRow->addWidget(filterEdit, 1);
    lay->addLayout(searchRow);

    auto *lst = new QListWidget(&dlg);
    const auto populateList = [this, lst](const QString &query)
    {
        lst->clear();
        const QString q = query.trimmed();
        for (const HistoryEntry &entry : m_history)
        {
            const QString title = entry.title.isEmpty() ? ztr("(Untitled)") : entry.title;
            if (!q.isEmpty() && !title.contains(q, Qt::CaseInsensitive) && !entry.url.contains(q, Qt::CaseInsensitive))
            {
                continue;
            }
            QString dateStr;
            if (entry.visitedAt > 0)
            {
                dateStr = QDateTime::fromSecsSinceEpoch(entry.visitedAt)
                              .toString(QStringLiteral("yyyy-MM-dd hh:mm"));
            }
            const QString label = dateStr.isEmpty()
                                      ? QStringLiteral("%1  —  %2").arg(title, entry.url)
                                      : QStringLiteral("[%1]  %2  —  %3").arg(dateStr, title, entry.url);
            auto *rowItem = new QListWidgetItem(label);
            rowItem->setData(Qt::UserRole, entry.url);
            lst->addItem(rowItem);
        }
    };
    populateList(QString());

    connect(filterEdit, &QLineEdit::textChanged, &dlg, populateList);
    connect(lst, &QListWidget::itemDoubleClicked, &dlg, [this, &dlg](QListWidgetItem *item)
            {
        if (item) {
            navigateTo(item->data(Qt::UserRole).toString());
            dlg.accept();
        } });
    lay->addWidget(lst, 1);

    auto *btnRow = new QHBoxLayout();
    QPushButton *openBtn = makeDialogButton(ztr("Open"), false, &dlg);
    connect(openBtn, &QPushButton::clicked, &dlg, [this, &dlg, lst]()
            {
        if (QListWidgetItem *item = lst->currentItem()) {
            navigateTo(item->data(Qt::UserRole).toString());
            dlg.accept();
        } });
    QPushButton *clearBtn = makeDialogButton(ztr("Clear History"), false, &dlg);
    connect(clearBtn, &QPushButton::clicked, &dlg, [this, &dlg, populateList, filterEdit]()
            {
        if (showClearBrowsingDataDialog(&dlg))
            populateList(filterEdit->text()); });
    btnRow->addWidget(openBtn);
    btnRow->addWidget(clearBtn);
    btnRow->addStretch(1);
    QPushButton *closeBtn = makeDialogButton(ztr("Close"), true, &dlg);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    lay->addLayout(btnRow);
    dlg.exec();
}

bool NetzacWindow::showClearBrowsingDataDialog(QWidget *dialogParent)
{
    ClearBrowsingDataDialog clearDlg(dialogParent ? dialogParent : this);
    if (clearDlg.exec() != QDialog::Accepted)
        return false;

    const ClearBrowsingDataOptions opts = clearDlg.options();
    if (!opts.anySelected())
        return false;

    NetzacPreferences::clearBrowsingData(opts, isPrivateWindow() ? activeProfile() : nullptr);

    if (opts.clearBrowsingHistory)
    {
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            auto *win = qobject_cast<NetzacWindow *>(top);
            if (!win || win->isPrivateWindow())
                continue;
            win->m_history.clear();
            win->m_visitedUrls.clear();
            for (const auto &entry : win->m_bookmarks)
            {
                if (!win->m_visitedUrls.contains(entry.second))
                    win->m_visitedUrls.append(entry.second);
            }
            if (win->m_urlBar)
                win->m_urlBar->setUrls(win->m_visitedUrls);
        }
        if (isPrivateWindow())
        {
            m_visitedUrls.clear();
            if (m_urlBar)
                m_urlBar->setUrls({});
        }
    }

    if (opts.clearSitePermissions)
    {
        m_prefs.sitePermissions.clear();
        PreferencesBus::instance()->broadcast(m_prefs);
    }

    if (m_statusLabel)
        m_statusLabel->setStatusText(ztr("Selected browsing data cleared."));

    return true;
}

void NetzacWindow::openPreferences()
{
    openPreferencesAtCategory(0);
}

void NetzacWindow::openPreferencesAtCategory(int categoryIndex)
{
    const BrowserTab *cur = currentTab();
    const bool prevDisableGpu = m_prefs.disableGpuAcceleration;
    const QString prevUiLanguage = m_prefs.uiLanguage;
    const auto prevTheme = m_prefs.uiTheme;
    const auto prevUiFontMode = m_prefs.uiFontMode;
    PreferencesDialog dlg(m_prefs, cur ? cur->currentUrl : QString(), this);
    if (categoryIndex > 0)
        dlg.selectCategory(categoryIndex);
    if (dlg.exec() == QDialog::Accepted)
    {
        const NetzacPreferences updated = dlg.preferences();
        updated.save();
        updated.apply(netzacProfile());
        if (updated.uiTheme != prevTheme || updated.uiFontMode != prevUiFontMode || dlg.didResetAll())
        {
            setUiFontMode(updated.uiFontMode);
            if (auto *app = qobject_cast<QApplication *>(QApplication::instance()))
                applyZacos9Theme(*app, updated.uiTheme);
        }
        m_pendingTerminalRestart = dlg.shouldRestartTerminals();
        PreferencesBus::instance()->broadcast(updated, dlg.didResetAll());
        m_pendingTerminalRestart = false;
        if (updated.disableGpuAcceleration != prevDisableGpu)
        {
            PlatinumAlertDialog alert(
                ztr("Preferences"),
                ztr("The GPU hardware acceleration setting will take effect after restarting Netzac."),
                QStringLiteral("info"),
                this);
            alert.exec();
        }
        if (updated.uiLanguage != prevUiLanguage)
        {
            PlatinumAlertDialog alert(
                ztr("Preferences"),
                ztr("The application language change will take effect after restarting Netzac."),
                QStringLiteral("info"),
                this);
            alert.exec();
        }
    }
}

void NetzacWindow::applyPreferences(const NetzacPreferences &prefs, bool resetAll)
{
    const QString prevSearchEngineId = m_prefs.searchEngineId;
    m_prefs = prefs;
    if (isPrivateWindow())
        m_prefs.apply(activeProfile());

    if (m_actLinkModeTabs)
    {
        const QSignalBlocker b(m_actLinkModeTabs);
        m_actLinkModeTabs->setChecked(m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Tabs);
    }
    if (m_actLinkModeWindows)
    {
        const QSignalBlocker b(m_actLinkModeWindows);
        m_actLinkModeWindows->setChecked(m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Windows);
    }
    if (m_actTabStyleLeft)
    {
        const QSignalBlocker b(m_actTabStyleLeft);
        m_actTabStyleLeft->setChecked(m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::IE45Left);
    }
    if (m_actTabStyleTop)
    {
        const QSignalBlocker b(m_actTabStyleTop);
        m_actTabStyleTop->setChecked(m_prefs.tabBarStyle == NetzacPreferences::TabBarStyle::ChromeTop);
    }

    if (isFullScreen())
    {
        m_preFsShowNavText = m_prefs.showNavButtonText;
    }
    else
    {
        applyNavToolbarCompact(m_prefs.showNavButtonText);
        if (m_actShowNavText)
        {
            const QSignalBlocker b(m_actShowNavText);
            m_actShowNavText->setChecked(m_prefs.showNavButtonText);
        }
    }

    if (!m_popupOpts.isPopup && !m_popupOpts.hideToolbar)
    {
        if (m_navToolbar)
            m_navToolbar->setVisible(m_prefs.showNavToolbar);
        if (m_actShowNav)
        {
            const QSignalBlocker b(m_actShowNav);
            m_actShowNav->setChecked(m_prefs.showNavToolbar);
        }
        if (m_locToolbar)
            m_locToolbar->setVisible(m_prefs.showLocationToolbar);
        if (m_actShowLoc)
        {
            const QSignalBlocker b(m_actShowLoc);
            m_actShowLoc->setChecked(m_prefs.showLocationToolbar);
        }
        if (isFullScreen())
        {
            m_preFsShowPers = m_prefs.showPersonalToolbar;
        }
        else
        {
            if (m_persToolbar)
                m_persToolbar->setVisible(m_prefs.showPersonalToolbar);
            if (m_actShowPers)
            {
                const QSignalBlocker b(m_actShowPers);
                m_actShowPers->setChecked(m_prefs.showPersonalToolbar);
            }
        }
    }
    if (m_status)
        m_status->setVisible(m_prefs.showStatusBar);
    if (m_actShowStatus)
    {
        const QSignalBlocker b(m_actShowStatus);
        m_actShowStatus->setChecked(m_prefs.showStatusBar);
    }

    if (resetAll)
    {
        m_bookmarks = BookmarkStorage::load();
        if (!isPrivateWindow())
        {
            m_history = HistoryStorage::load();
            m_visitedUrls.clear();
            for (const auto &entry : m_bookmarks)
            {
                if (!m_visitedUrls.contains(entry.second))
                    m_visitedUrls.append(entry.second);
            }
            if (m_urlBar)
                m_urlBar->setUrls(m_visitedUrls);
        }
        while (m_tabs.size() > 1)
            closeTab(int(m_tabs.size()) - 1);
        navigateTo(m_prefs.homeUrl);
    }

    if (!resetAll && !m_popupOpts.isPopup && m_prefs.linkOpenMode == NetzacPreferences::LinkOpenMode::Windows && m_tabs.size() > 1)
    {
        detachAllOtherTabsToWindows();
    }

    updateTabBarPlacement();
    if (m_tabBar)
        m_tabBar->setCollapsed(m_prefs.leftTabsCollapsed);
    if (m_leftChrome)
        m_leftChrome->updateGeometry();
    syncSitesSidebarUi();

    if (m_sitesSidebarView && m_sitesSidebarView->page())
    {
        QWebEnginePage *sbPage = m_sitesSidebarView->page();
        sbPage->settings()->setAttribute(QWebEngineSettings::AutoLoadImages, m_prefs.autoloadImages);
        sbPage->settings()->setAttribute(
            QWebEngineSettings::JavascriptEnabled,
            m_sitesSidebarShowingTerminal ? true : m_prefs.enableJavaScript);
        sbPage->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, !m_prefs.autoplayMedia);
        applyAppearanceToPage(sbPage, m_prefs);
    }

    for (BrowserTab &tab : m_tabs)
    {
        if (!resetAll && m_prefs.searchEngineId != prevSearchEngineId && tab.showingBuiltin && (tab.currentUrl == QLatin1String("about:netzac") || tab.currentUrl == QLatin1String("about:navigator") || tab.currentUrl == QLatin1String("about:netscape")))
        {
            loadBuiltinAbout(&tab, tab.currentUrl);
        }
        if (tab.page)
        {
            tab.page->settings()->setAttribute(
                QWebEngineSettings::AutoLoadImages, m_prefs.autoloadImages);
            tab.page->settings()->setAttribute(
                QWebEngineSettings::JavascriptEnabled,
                tab.showingTerminal ? true : m_prefs.enableJavaScript);
            tab.page->settings()->setAttribute(
                QWebEngineSettings::PlaybackRequiresUserGesture, !m_prefs.autoplayMedia);
            applyAppearanceToPage(tab.page, m_prefs);
        }
        if (tab.calm)
            tab.calm->setConfig(m_prefs.calm);
    }
    if (!m_devToolsTargetPage)
        m_devToolsDetached = m_prefs.devToolsDetached;
    applyTerminalSettingsToAll(m_prefs.terminal, resetAll || m_pendingTerminalRestart);
    rebuildPersonalToolbar();
    if (!m_windowFocused && isMinimized() && isHibernationEligible())
    {
        if (!m_freezeTimer.isActive())
            m_freezeTimer.start();
        if (!m_discardTimer.isActive())
            m_discardTimer.start();
    }
    else if (!isMinimized() || !isHibernationEligible())
    {
        m_freezeTimer.stop();
        m_discardTimer.stop();
    }
}

void NetzacWindow::installPasswordHelpers(NetzacWebPage *page, const QUrl &url)
{
    if (!page || !url.isValid())
        return;
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return;
    const QString host = url.host().trimmed().toLower();
    if (host.isEmpty() || !PasswordStorage::isAvailable())
        return;

    const QVector<PasswordStorage::Credential> saved = PasswordStorage::lookupCredentials(host);
    QJsonArray credsArr;
    for (const PasswordStorage::Credential &c : saved)
    {
        QJsonObject obj;
        obj.insert(QStringLiteral("user"), c.username);
        obj.insert(QStringLiteral("pass"), c.password);
        credsArr.append(obj);
    }
    const QString credsJson = QString::fromUtf8(QJsonDocument(credsArr).toJson(QJsonDocument::Compact));

    QJsonObject metaObj;
    metaObj.insert(QStringLiteral("host"), host);
    metaObj.insert(QStringLiteral("header"), ztr("Saved Passwords for %1").arg(host));
    metaObj.insert(QStringLiteral("fillHint"), ztr("Fill login and password"));
    const QString metaJson = QString::fromUtf8(QJsonDocument(metaObj).toJson(QJsonDocument::Compact));

    const QString script = QStringLiteral(
                               "(function(){\n"
                               "var newCreds = %1;\n"
                               "var meta = %2;\n"
                               "if (!window.__netzacPwState) {\n"
                               "  window.__netzacPwState = { creds: newCreds, host: meta.host, labels: meta, hooked: false, lastSent: '', lastAt: 0 };\n"
                               "} else {\n"
                               "  window.__netzacPwState.creds = newCreds;\n"
                               "  window.__netzacPwState.host = meta.host;\n"
                               "  window.__netzacPwState.labels = meta;\n"
                               "}\n"
                               "var state = window.__netzacPwState;\n"
                               "function isVisibleInput(el) {\n"
                               "  if (!el || el.tagName !== 'INPUT' || el.disabled || el.readOnly) return false;\n"
                               "  var t = (el.type || 'text').toLowerCase();\n"
                               "  if (t === 'hidden' || t === 'submit' || t === 'button' || t === 'reset' || t === 'checkbox' || t === 'radio' || t === 'file' || t === 'image') return false;\n"
                               "  if (el.getClientRects && el.getClientRects().length === 0 && el.offsetWidth === 0 && el.offsetHeight === 0) return false;\n"
                               "  return true;\n"
                               "}\n"
                               "function isPasswordInput(el) {\n"
                               "  return isVisibleInput(el) && (el.type || '').toLowerCase() === 'password';\n"
                               "}\n"
                               "function isTextLoginCandidate(el) {\n"
                               "  if (!isVisibleInput(el)) return false;\n"
                               "  var t = (el.type || 'text').toLowerCase();\n"
                               "  return t === 'text' || t === 'email' || t === 'tel' || t === '';\n"
                               "}\n"
                               "function hasLoginHint(el) {\n"
                               "  var ac = (el.getAttribute('autocomplete') || '').toLowerCase();\n"
                               "  if (ac.indexOf('username') >= 0 || ac.indexOf('email') >= 0) return true;\n"
                               "  if ((el.type || '').toLowerCase() === 'email') return true;\n"
                               "  var hay = ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' + (el.getAttribute('aria-label') || '')).toLowerCase();\n"
                               "  return /user|login|email|e-mail|mail|account|identifier|signin|cpf|phone/.test(hay);\n"
                               "}\n"
                               "function findContainer(el) {\n"
                               "  if (el && el.form) return el.form;\n"
                               "  var cur = el ? el.parentElement : null;\n"
                               "  while (cur && cur !== document.body && cur !== document.documentElement) {\n"
                               "    if (cur.querySelector && cur.querySelector('input[type=\"password\"]')) return cur;\n"
                               "    cur = cur.parentElement;\n"
                               "  }\n"
                               "  return document;\n"
                               "}\n"
                               "function findPairFor(anchor) {\n"
                               "  var scope = anchor ? findContainer(anchor) : document;\n"
                               "  var all = Array.prototype.slice.call(scope.querySelectorAll('input'));\n"
                               "  var pwEl = null;\n"
                               "  if (isPasswordInput(anchor)) {\n"
                               "    pwEl = anchor;\n"
                               "  } else {\n"
                               "    for (var i = 0; i < all.length; i++) {\n"
                               "      if (isPasswordInput(all[i])) { pwEl = all[i]; break; }\n"
                               "    }\n"
                               "  }\n"
                               "  var userEl = null;\n"
                               "  if (pwEl) {\n"
                               "    for (var j = 0; j < all.length; j++) {\n"
                               "      if (all[j] === pwEl) break;\n"
                               "      if (isTextLoginCandidate(all[j])) userEl = all[j];\n"
                               "    }\n"
                               "  }\n"
                               "  if (!userEl && isTextLoginCandidate(anchor)) userEl = anchor;\n"
                               "  return { userEl: userEl, pwEl: pwEl };\n"
                               "}\n"
                               "function isLoginOrPasswordField(el) {\n"
                               "  if (!isVisibleInput(el)) return false;\n"
                               "  if (isPasswordInput(el)) return true;\n"
                               "  if (!isTextLoginCandidate(el)) return false;\n"
                               "  var pair = findPairFor(el);\n"
                               "  if (pair.pwEl && pair.userEl === el) return true;\n"
                               "  return hasLoginHint(el);\n"
                               "}\n"
                               "function setNativeValue(el, val) {\n"
                               "  if (!el) return;\n"
                               "  var proto = window.HTMLInputElement ? window.HTMLInputElement.prototype : null;\n"
                               "  var desc = proto ? Object.getOwnPropertyDescriptor(proto, 'value') : null;\n"
                               "  if (desc && desc.set) desc.set.call(el, val);\n"
                               "  else el.value = val;\n"
                               "  el.dispatchEvent(new Event('input', { bubbles: true, composed: true }));\n"
                               "  el.dispatchEvent(new Event('change', { bubbles: true, composed: true }));\n"
                               "}\n"
                               "function fillWithCred(anchor, cred) {\n"
                               "  if (!cred) return false;\n"
                               "  var pair = findPairFor(anchor);\n"
                               "  if (!pair.userEl && !pair.pwEl) {\n"
                               "    var inputs = Array.prototype.slice.call(document.querySelectorAll('input'));\n"
                               "    for (var i = 0; i < inputs.length; i++) {\n"
                               "      if (isPasswordInput(inputs[i])) { pair = findPairFor(inputs[i]); break; }\n"
                               "    }\n"
                               "    if (!pair.userEl) {\n"
                               "      for (var k = 0; k < inputs.length; k++) {\n"
                               "        if (isTextLoginCandidate(inputs[k]) && hasLoginHint(inputs[k])) { pair.userEl = inputs[k]; break; }\n"
                               "      }\n"
                               "    }\n"
                               "  }\n"
                               "  if (pair.userEl) setNativeValue(pair.userEl, cred.user || '');\n"
                               "  if (pair.pwEl) setNativeValue(pair.pwEl, cred.pass || '');\n"
                               "  var focusTarget = pair.pwEl || pair.userEl;\n"
                               "  if (focusTarget && focusTarget.focus) focusTarget.focus();\n"
                               "  return !!(pair.userEl || pair.pwEl);\n"
                               "}\n"
                               "window.__netzacFillCred = function(user, pass) {\n"
                               "  var anchor = (document.activeElement && document.activeElement.tagName === 'INPUT') ? document.activeElement : null;\n"
                               "  return fillWithCred(anchor, { user: user, pass: pass });\n"
                               "};\n"
                               "var POPUP_ID = 'zacos9-pw-autofill-popup';\n"
                               "function hidePopup() {\n"
                               "  var el = document.getElementById(POPUP_ID);\n"
                               "  if (el && el.parentNode) el.parentNode.removeChild(el);\n"
                               "  state.anchor = null;\n"
                               "}\n"
                               "function showPopup(anchor) {\n"
                               "  if (!anchor || !state.creds || !state.creds.length) { hidePopup(); return; }\n"
                               "  var root = document.documentElement || document.body;\n"
                               "  if (!root) return;\n"
                               "  var existing = document.getElementById(POPUP_ID);\n"
                               "  if (existing && existing.parentNode) existing.parentNode.removeChild(existing);\n"
                               "  state.anchor = anchor;\n"
                               "  var rect = anchor.getBoundingClientRect();\n"
                               "  var box = document.createElement('div');\n"
                               "  box.id = POPUP_ID;\n"
                               "  var w = Math.max(230, Math.round(rect.width));\n"
                               "  var left = Math.max(4, Math.min(window.innerWidth - w - 6, Math.round(rect.left)));\n"
                               "  var top = Math.round(rect.bottom + 2);\n"
                               "  box.style.cssText = 'position:fixed !important;left:' + left + 'px !important;top:' + top + 'px !important;' +\n"
                               "    'min-width:' + w + 'px !important;max-width:360px !important;z-index:2147483647 !important;' +\n"
                               "    'background:#eeeeee !important;color:#000000 !important;border:1px solid #000000 !important;' +\n"
                               "    'box-shadow:2px 2px 0 rgba(0,0,0,0.35),inset 1px 1px 0 #ffffff,inset -1px -1px 0 #999999 !important;' +\n"
                               "    'font-family:\"ZacOS 9 System\",Cloecoal,sans-serif !important;font-size:12px !important;line-height:1.3 !important;' +\n"
                               "    'padding:2px !important;box-sizing:border-box !important;text-align:left !important;';\n"
                               "  var hdr = document.createElement('div');\n"
                               "  hdr.textContent = state.labels.header;\n"
                               "  hdr.style.cssText = 'padding:3px 7px !important;font-size:11px !important;font-weight:bold !important;' +\n"
                               "    'color:#333333 !important;background:#dddddd !important;border-bottom:1px solid #999999 !important;' +\n"
                               "    'white-space:nowrap !important;overflow:hidden !important;text-overflow:ellipsis !important;';\n"
                               "  box.appendChild(hdr);\n"
                               "  state.creds.forEach(function(cred) {\n"
                               "    var item = document.createElement('div');\n"
                               "    item.style.cssText = 'padding:5px 8px !important;cursor:pointer !important;display:flex !important;' +\n"
                               "      'flex-direction:column !important;gap:1px !important;background:transparent !important;color:#000000 !important;';\n"
                               "    var uSpan = document.createElement('span');\n"
                               "    uSpan.textContent = cred.user;\n"
                               "    uSpan.style.cssText = 'font-weight:bold !important;font-size:12px !important;color:inherit !important;' +\n"
                               "      'white-space:nowrap !important;overflow:hidden !important;text-overflow:ellipsis !important;';\n"
                               "    var hSpan = document.createElement('span');\n"
                               "    hSpan.textContent = '\\u2022\\u2022\\u2022\\u2022\\u2022\\u2022\\u2022\\u2022  \\u2014  ' + state.labels.fillHint;\n"
                               "    hSpan.style.cssText = 'font-size:10px !important;color:#444444 !important;';\n"
                               "    item.appendChild(uSpan);\n"
                               "    item.appendChild(hSpan);\n"
                               "    item.addEventListener('mouseenter', function() {\n"
                               "      item.style.setProperty('background', '#3366cc', 'important');\n"
                               "      item.style.setProperty('color', '#ffffff', 'important');\n"
                               "      hSpan.style.setProperty('color', '#eeeeee', 'important');\n"
                               "    });\n"
                               "    item.addEventListener('mouseleave', function() {\n"
                               "      item.style.setProperty('background', 'transparent', 'important');\n"
                               "      item.style.setProperty('color', '#000000', 'important');\n"
                               "      hSpan.style.setProperty('color', '#444444', 'important');\n"
                               "    });\n"
                               "    item.addEventListener('mousedown', function(e) {\n"
                               "      e.preventDefault();\n"
                               "      e.stopPropagation();\n"
                               "      fillWithCred(anchor, cred);\n"
                               "      hidePopup();\n"
                               "    });\n"
                               "    box.appendChild(item);\n"
                               "  });\n"
                               "  root.appendChild(box);\n"
                               "  var bRect = box.getBoundingClientRect();\n"
                               "  if (bRect.bottom > window.innerHeight - 4 && rect.top > bRect.height + 6) {\n"
                               "    box.style.setProperty('top', Math.round(rect.top - bRect.height - 2) + 'px', 'important');\n"
                               "  }\n"
                               "}\n"
                               "function reportCredFromScope(scope) {\n"
                               "  if (!scope) return;\n"
                               "  var pw = scope.querySelector ? scope.querySelector('input[type=\"password\"]') : null;\n"
                               "  if (!pw || !pw.value) return;\n"
                               "  var inputs = Array.prototype.slice.call(scope.querySelectorAll('input'));\n"
                               "  var userVal = '';\n"
                               "  for (var j = 0; j < inputs.length; j++) {\n"
                               "    if (inputs[j] === pw) break;\n"
                               "    var t = (inputs[j].type || 'text').toLowerCase();\n"
                               "    if ((t === 'text' || t === 'email' || t === 'tel' || t === '') && inputs[j].value) userVal = inputs[j].value;\n"
                               "  }\n"
                               "  if (!userVal) return;\n"
                               "  var payload = JSON.stringify({ host: state.host, user: userVal, pass: pw.value });\n"
                               "  var now = Date.now();\n"
                               "  if (state.lastSent === payload && (now - state.lastAt) < 2000) return;\n"
                               "  state.lastSent = payload;\n"
                               "  state.lastAt = now;\n"
                               "  console.debug('__NETZAC_CRED__:' + payload);\n"
                               "}\n"
                               "if (!state.hooked) {\n"
                               "  state.hooked = true;\n"
                               "  document.addEventListener('submit', function(e) {\n"
                               "    if (e.target && e.target.tagName === 'FORM') reportCredFromScope(e.target);\n"
                               "  }, true);\n"
                               "  document.addEventListener('focusin', function(e) {\n"
                               "    var el = e.target;\n"
                               "    if (isLoginOrPasswordField(el)) showPopup(el);\n"
                               "  }, true);\n"
                               "  document.addEventListener('mousedown', function(e) {\n"
                               "    var pop = document.getElementById(POPUP_ID);\n"
                               "    if (pop && pop.contains(e.target)) return;\n"
                               "    if (isLoginOrPasswordField(e.target)) {\n"
                               "      setTimeout(function() { showPopup(e.target); }, 0);\n"
                               "      return;\n"
                               "    }\n"
                               "    hidePopup();\n"
                               "  }, true);\n"
                               "  document.addEventListener('keydown', function(e) {\n"
                               "    if (e.key === 'Escape') { hidePopup(); return; }\n"
                               "    if (e.key === 'Enter' && isPasswordInput(e.target)) {\n"
                               "      reportCredFromScope(findContainer(e.target));\n"
                               "    }\n"
                               "  }, true);\n"
                               "  document.addEventListener('click', function(e) {\n"
                               "    var btn = e.target && e.target.closest ? e.target.closest('button,input[type=\"submit\"]') : null;\n"
                               "    if (btn) {\n"
                               "      var scope = btn.form || findContainer(btn);\n"
                               "      reportCredFromScope(scope);\n"
                               "    }\n"
                               "  }, true);\n"
                               "  window.addEventListener('scroll', hidePopup, true);\n"
                               "  window.addEventListener('resize', hidePopup);\n"
                               "}\n"
                               "if (document.activeElement && isLoginOrPasswordField(document.activeElement)) {\n"
                               "  showPopup(document.activeElement);\n"
                               "}\n"
                               "})();")
                               .arg(credsJson, metaJson);

    page->runJavaScript(script, QWebEngineScript::ApplicationWorld);
}

void NetzacWindow::fillCredentialInPage(
    NetzacWebPage *page,
    const QString &username,
    const QString &password)
{
    if (!page)
        return;

    QJsonObject obj;
    obj.insert(QStringLiteral("user"), username);
    obj.insert(QStringLiteral("pass"), password);
    const QString credJson = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    const QString js = QStringLiteral(
                           "(function(){\n"
                           "  var c = %1;\n"
                           "  if (window.__netzacFillCred) {\n"
                           "    window.__netzacFillCred(c.user, c.pass);\n"
                           "  }\n"
                           "})();")
                           .arg(credJson);

    page->runJavaScript(js, QWebEngineScript::ApplicationWorld);
    if (m_statusLabel)
        m_statusLabel->setStatusText(ztr("Filled saved credentials for %1").arg(username));
}

void NetzacWindow::handleCredentialSubmitted(const QString &host, const QString &username, const QString &password)
{
    if (isPrivateWindow() || !m_prefs.rememberPasswords || !PasswordStorage::isAvailable())
        return;

    const QVector<PasswordStorage::Credential> existingList = PasswordStorage::lookupCredentials(host);
    for (const PasswordStorage::Credential &existing : existingList)
    {
        if (existing.username == username && existing.password == password)
            return;
    }

    PlatinumDialog dlg(this);
    dlg.setWindowTitle(ztr("Save Password"));
    dlg.setFixedWidth(380);
    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(12, 12, 12, 12);
    lay->setSpacing(10);

    auto *top = new QHBoxLayout();
    auto *iconLbl = new QLabel(&dlg);
    iconLbl->setPixmap(makeAlertIcon(QStringLiteral("question"), 32));
    iconLbl->setAlignment(Qt::AlignTop);
#if defined(Q_OS_WIN)
    const QString promptText =
        ztr("Do you want Netzac to save the password for \"%1\" on %2 in Windows Credential Manager?")
            .arg(username, host);
#else
    const QString promptText =
        ztr("Do you want Netzac to save the password for \"%1\" on %2 in ZacOS Keychain?")
            .arg(username, host);
#endif
    auto *msgLbl = new QLabel(promptText, &dlg);
    msgLbl->setWordWrap(true);
    top->addWidget(iconLbl);
    top->addWidget(msgLbl, 1);
    lay->addLayout(top);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    QPushButton *noBtn = makeDialogButton(ztr("Not Now"), false, &dlg);
    QPushButton *yesBtn = makeDialogButton(ztr("Save Password"), true, &dlg);
    yesBtn->setMinimumWidth(130);
    connect(noBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(yesBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(noBtn);
    btnRow->addWidget(yesBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() == QDialog::Accepted)
    {
        if (PasswordStorage::saveCredential(host, username, password))
        {
            if (m_statusLabel)
            {
#if defined(Q_OS_WIN)
                m_statusLabel->setStatusText(
                    ztr("Saved password for %1 in Windows Credential Manager").arg(host));
#else
                m_statusLabel->setStatusText(ztr("Saved password for %1 in ZacOS Keychain").arg(host));
#endif
            }
            if (const BrowserTab *cur = currentTab())
                installPasswordHelpers(cur->page, QUrl(cur->currentUrl));
        }
    }
}

void NetzacWindow::showAbout()
{
    AboutDialog(this).exec();
}

namespace
{

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    bool mapWebEnginePermissionType(
        QWebEnginePermission::PermissionType qtType,
        NetzacPreferences::PermissionType *out)
    {
        using QT = QWebEnginePermission::PermissionType;
        using PT = NetzacPreferences::PermissionType;
        switch (qtType)
        {
        case QT::Geolocation:
            *out = PT::Geolocation;
            return true;
        case QT::Notifications:
            *out = PT::Notifications;
            return true;
        case QT::MediaAudioCapture:
            *out = PT::MediaAudioCapture;
            return true;
        case QT::MediaVideoCapture:
            *out = PT::MediaVideoCapture;
            return true;
        case QT::MediaAudioVideoCapture:
            *out = PT::MediaAudioVideoCapture;
            return true;
        case QT::ClipboardReadWrite:
            *out = PT::ClipboardReadWrite;
            return true;
        case QT::DesktopVideoCapture:
            *out = PT::DesktopVideoCapture;
            return true;
        case QT::DesktopAudioVideoCapture:
            *out = PT::DesktopAudioVideoCapture;
            return true;
        case QT::MouseLock:
            *out = PT::MouseLock;
            return true;
        case QT::LocalFontsAccess:
            *out = PT::LocalFontsAccess;
            return true;
        case QT::Unsupported:
            return false;
        }
        return false;
    }
#else
    bool mapLegacyFeatureType(
        QWebEnginePage::Feature feature,
        NetzacPreferences::PermissionType *out)
    {
        using PT = NetzacPreferences::PermissionType;
        switch (feature)
        {
        case QWebEnginePage::Geolocation:
            *out = PT::Geolocation;
            return true;
        case QWebEnginePage::Notifications:
            *out = PT::Notifications;
            return true;
        case QWebEnginePage::MediaAudioCapture:
            *out = PT::MediaAudioCapture;
            return true;
        case QWebEnginePage::MediaVideoCapture:
            *out = PT::MediaVideoCapture;
            return true;
        case QWebEnginePage::MediaAudioVideoCapture:
            *out = PT::MediaAudioVideoCapture;
            return true;
        case QWebEnginePage::ClipboardReadWrite:
            *out = PT::ClipboardReadWrite;
            return true;
        case QWebEnginePage::DesktopVideoCapture:
            *out = PT::DesktopVideoCapture;
            return true;
        case QWebEnginePage::DesktopAudioVideoCapture:
            *out = PT::DesktopAudioVideoCapture;
            return true;
        case QWebEnginePage::MouseLock:
            *out = PT::MouseLock;
            return true;
        case QWebEnginePage::LocalFontsAccess:
            *out = PT::LocalFontsAccess;
            return true;
        }
        return false;
    }
#endif

} // namespace

void NetzacWindow::handleWebPermissionRequest(
    NetzacWebPage *page,
    const QUrl &origin,
    NetzacPreferences::PermissionType type,
    std::function<void(bool)> responder)
{
    const QString normOrigin = NetzacPreferences::normalizePermissionOrigin(origin);
    if (normOrigin.isEmpty())
    {
        responder(false);
        return;
    }

    // 1. Check saved per-website rules (Always / Never / Preferences)
    const QVector<NetzacPreferences::SitePermissionRule> savedRules =
        NetzacPreferences::loadSitePermissions();
    m_prefs.sitePermissions = savedRules;
    bool hasSiteRule = false;
    const auto sitePolicy = m_prefs.sitePolicyFor(normOrigin, type, &hasSiteRule);
    if (hasSiteRule)
    {
        responder(sitePolicy == NetzacPreferences::PermissionPolicy::Allow);
        return;
    }

    // 2. Check tab-scoped "Just Now" grants
    const QPair<QString, int> permKey(normOrigin, int(type));
    BrowserTab *targetTab = nullptr;
    for (BrowserTab &tab : m_tabs)
    {
        if (tab.page == page)
        {
            targetTab = &tab;
            break;
        }
    }
    if (!targetTab)
        targetTab = currentTab();
    if (targetTab && targetTab->oncePermissions.contains(permKey))
    {
        responder(true);
        return;
    }

    // 3. Check global default policy for this permission type
    const auto defPolicy = m_prefs.defaultPolicyFor(type);
    if (defPolicy == NetzacPreferences::PermissionPolicy::Allow)
    {
        responder(true);
        return;
    }
    if (defPolicy == NetzacPreferences::PermissionPolicy::Deny)
    {
        responder(false);
        return;
    }

    // 4. Coalesce concurrent requests for the same (origin, type) into one prompt dialog
    const bool alreadyOpen = m_pendingPermissionCallbacks.contains(permKey);
    m_pendingPermissionCallbacks[permKey].append(std::move(responder));
    if (alreadyOpen)
        return;

    QPointer<NetzacWebPage> pagePtr(page);
    auto *dlg = new PermissionPromptDialog(origin, type, this);
    connect(dlg, &PermissionPromptDialog::decided, this,
            [this, permKey, normOrigin, type, pagePtr](PermissionPromptDialog::Decision decision)
            {
                const QVector<std::function<void(bool)>> callbacks =
                    m_pendingPermissionCallbacks.take(permKey);

                bool allowed = false;
                switch (decision)
                {
                case PermissionPromptDialog::Decision::Always:
                    NetzacPreferences::upsertSitePermission(
                        normOrigin, type, NetzacPreferences::PermissionPolicy::Allow);
                    m_prefs.sitePermissions = NetzacPreferences::loadSitePermissions();
                    allowed = true;
                    break;
                case PermissionPromptDialog::Decision::Never:
                    NetzacPreferences::upsertSitePermission(
                        normOrigin, type, NetzacPreferences::PermissionPolicy::Deny);
                    m_prefs.sitePermissions = NetzacPreferences::loadSitePermissions();
                    allowed = false;
                    break;
                case PermissionPromptDialog::Decision::JustNow:
                    if (pagePtr)
                    {
                        for (BrowserTab &tab : m_tabs)
                        {
                            if (tab.page == pagePtr)
                            {
                                tab.oncePermissions.insert(permKey);
                                break;
                            }
                        }
                    }
                    allowed = true;
                    break;
                case PermissionPromptDialog::Decision::Dismissed:
                    allowed = false;
                    break;
                }

                for (const auto &cb : callbacks)
                {
                    if (cb)
                        cb(allowed);
                }
            });

    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void NetzacWindow::handleWebAuthUxRequested(QWebEngineWebAuthUxRequest *request)
{
    if (!request)
        return;

    if (m_webAuthDialog)
    {
        m_webAuthDialog->close();
        m_webAuthDialog.clear();
    }

    if (request->state() == QWebEngineWebAuthUxRequest::WebAuthUxState::RequestFailed && request->requestFailureReason() == QWebEngineWebAuthUxRequest::RequestFailureReason::WinUserCancelled)
    {
        request->cancel();
        return;
    }

    m_webAuthDialog = new WebAuthDialog(request, this);
}
#endif

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
void NetzacWindow::handlePermissionRequested(QWebEnginePermission permission)
{
    if (!permission.isValid())
        return;

    NetzacPreferences::PermissionType mapped = NetzacPreferences::PermissionType::Geolocation;
    if (!mapWebEnginePermissionType(permission.permissionType(), &mapped))
    {
        permission.deny();
        return;
    }

    auto *reqPage = qobject_cast<NetzacWebPage *>(sender());
    handleWebPermissionRequest(reqPage, permission.origin(), mapped, [permission](bool allowed)
                               {
        if (!permission.isValid())
            return;
        if (allowed)
            permission.grant();
        else
            permission.deny(); });
}
#else
void NetzacWindow::handleFeaturePermissionRequested(
    NetzacWebPage *page,
    const QUrl &securityOrigin,
    QWebEnginePage::Feature feature)
{
    if (!page)
        return;

    NetzacPreferences::PermissionType mapped = NetzacPreferences::PermissionType::Geolocation;
    if (!mapLegacyFeatureType(feature, &mapped))
    {
        page->setFeaturePermission(securityOrigin, feature, QWebEnginePage::PermissionDeniedByUser);
        return;
    }

    QPointer<NetzacWebPage> pagePtr(page);
    handleWebPermissionRequest(page, securityOrigin, mapped,
                               [pagePtr, securityOrigin, feature](bool allowed)
                               {
                                   if (!pagePtr)
                                       return;
                                   pagePtr->setFeaturePermission(
                                       securityOrigin,
                                       feature,
                                       allowed
                                           ? QWebEnginePage::PermissionGrantedByUser
                                           : QWebEnginePage::PermissionDeniedByUser);
                               });
}
#endif

bool NetzacWindow::isHibernationEligible() const
{
    return m_prefs.energySaverMode || HibernationManager::isSystemEnergySaverActive();
}

bool NetzacWindow::canHibernateTab(const BrowserTab &tab) const
{
    if (!tab.page)
        return false;
    if (tab.showingTerminal || !tab.terminalBridge.isNull())
        return false;
    if (tab.page->recentlyAudible() && !tab.page->isAudioMuted())
        return false;
    if (HibernationManager::instance()->hasOngoingDownloadForPage(tab.page))
        return false;
    if (tab.page->devToolsPage())
        return false;
    return true;
}

void NetzacWindow::freezeTab(BrowserTab &tab)
{
    if (!canHibernateTab(tab))
        return;
    if (tab.page->lifecycleState() != QWebEnginePage::LifecycleState::Active)
        return;
    tab.page->setVisible(false);
    tab.page->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
}

void NetzacWindow::discardTab(BrowserTab &tab)
{
    if (!canHibernateTab(tab) || tab.showingBuiltin)
        return;
    if (tab.page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded)
        return;
    tab.page->setVisible(false);
    tab.page->setLifecycleState(QWebEnginePage::LifecycleState::Discarded);
}

void NetzacWindow::wakeTab(BrowserTab *tab)
{
    if (!tab || !tab->page)
        return;
    const bool wasDiscarded =
        (tab->page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded);
    tab->page->setVisible(true);
    tab->page->setLifecycleState(QWebEnginePage::LifecycleState::Active);
    tab->inactiveSinceMs = 0;
    if (wasDiscarded && tab->showingBuiltin)
        loadBuiltinAbout(tab, tab->currentUrl);
}

void NetzacWindow::onWindowFocusLost()
{
    if (!m_windowFocused)
        return;
    m_windowFocused = false;
    if (isMinimized() && isHibernationEligible())
    {
        m_freezeTimer.start(HibernationManager::kFreezeDelayMs);
        m_discardTimer.start(HibernationManager::kDiscardDelayMs);
    }
}

void NetzacWindow::onWindowFocusGained()
{
    m_windowFocused = true;
    m_freezeTimer.stop();
    m_discardTimer.stop();
    wakeTab(currentTab());
}

void NetzacWindow::handleFreezeTimeout()
{
    if (m_windowFocused || !isMinimized() || !isHibernationEligible())
        return;
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (i != m_currentTabIndex)
            freezeTab(m_tabs[i]);
    }
}

void NetzacWindow::handleDiscardTimeout()
{
    if (m_windowFocused || !isMinimized() || !isHibernationEligible() || m_tabs.size() <= 1)
        return;
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (i != m_currentTabIndex)
            discardTab(m_tabs[i]);
    }
}

void NetzacWindow::handleLowMemoryPressure()
{
    if (m_tabs.size() <= 1)
        return;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (i == m_currentTabIndex)
            continue;
        BrowserTab &tab = m_tabs[i];
        if (tab.inactiveSinceMs <= 0)
            continue;
        if ((nowMs - tab.inactiveSinceMs) >= HibernationManager::kLowMemoryMinInactiveMs)
            discardTab(tab);
    }
}

void NetzacWindow::sweepBackgroundTabs()
{
    if (m_tabs.size() <= 1 || !isHibernationEligible())
        return;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (i == m_currentTabIndex)
            continue;
        BrowserTab &tab = m_tabs[i];
        if (tab.inactiveSinceMs <= 0)
            continue;
        const qint64 elapsed = nowMs - tab.inactiveSinceMs;
        if (elapsed >= HibernationManager::kDiscardDelayMs)
            discardTab(tab);
        else if (elapsed >= HibernationManager::kFreezeDelayMs)
            freezeTab(tab);
    }
}
