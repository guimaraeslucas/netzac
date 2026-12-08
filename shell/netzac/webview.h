#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QPoint>
#include <QString>
#include <QUrl>
#include <QWebEngineContextMenuRequest>
#include <QWebEnginePage>
#include <QWebEngineView>

class QContextMenuEvent;
class QEvent;
class QWebEngineProfile;
struct NetzacPreferences;

struct WebContextMenuData {
    QPoint globalPos;
    QUrl linkUrl;
    QWebEngineContextMenuRequest::MediaType mediaType = QWebEngineContextMenuRequest::MediaTypeNone;
    QUrl mediaUrl;
    bool isContentEditable = false;
    QString selectedText;
};

class NetzacWebPage : public QWebEnginePage {
    Q_OBJECT

public:
    explicit NetzacWebPage(QWebEngineProfile *profile, QObject *parent = nullptr);

    void setBuiltInPage(bool isBuiltIn);
    bool isBuiltInPage() const { return m_isBuiltInPage; }
    bool wasContextMenuPreventedRecently() const;
    void resetContextMenuPrevented();

signals:
    void aboutTerminalRequested();
    void mainFrameNavigationRequested(const QUrl &url, QWebEnginePage::NavigationType type);
    void credentialSubmitted(const QString &host, const QString &username, const QString &password);

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override;
    void javaScriptConsoleMessage(
        JavaScriptConsoleMessageLevel level,
        const QString &message,
        int lineNumber,
        const QString &sourceID) override;

private:
    bool m_isBuiltInPage = false;
    bool m_lastContextMenuPrevented = false;
    QElapsedTimer m_contextMenuPreventedTimer;
};

void installNetzacScripts(QWebEngineProfile *profile, const NetzacPreferences &prefs);
void applyAppearanceToPage(QWebEnginePage *page, const NetzacPreferences &prefs);

class NetzacWebView : public QWebEngineView {
    Q_OBJECT

public:
    using WindowCreator = std::function<QWebEngineView *(QWebEnginePage::WebWindowType)>;

    explicit NetzacWebView(QWidget *parent = nullptr);

    void setWindowCreator(WindowCreator creator);
    void setTerminalMode(bool enabled);
    bool isTerminalMode() const { return m_terminalMode; }

signals:
    void contextMenuRequested(const WebContextMenuData &data);

protected:
    bool event(QEvent *event) override;
    QWebEngineView *createWindow(QWebEnginePage::WebWindowType type) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    WindowCreator m_windowCreator;
    bool m_terminalMode = false;
};
