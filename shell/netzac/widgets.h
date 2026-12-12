#pragma once

#include <functional>
#include <memory>

#include <QComboBox>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEnterEvent;
class QHideEvent;
class QLineEdit;
class QListWidget;
class QMenu;
class QMimeData;
class QMouseEvent;
class QPaintEvent;
class QPropertyAnimation;
class QResizeEvent;
class QShowEvent;
class QVBoxLayout;
class WaylandLayerSplash;

class PlatinumNavButton : public QPushButton {
    Q_OBJECT

public:
    using HistoryMenuProvider = std::function<void(QMenu &)>;

    PlatinumNavButton(const QString &label, const QString &iconName, QWidget *parent = nullptr);

    void setHistoryMenuProvider(HistoryMenuProvider provider);
    void setIconName(const QString &iconName);
    void setShowText(bool show);
    bool showText() const { return m_showText; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private slots:
    void onHoldTimeout();

private:
    void showHistoryPopup();

    QString m_label;
    bool m_hovered = false;
    bool m_showText = true;
    QPixmap m_iconPm;
    QPixmap m_disabledPm;
    HistoryMenuProvider m_historyMenuProvider;
    bool m_holdTriggered = false;
    QTimer m_holdTimer;
};

class PlatinumCompactButton : public QPushButton {
    Q_OBJECT

public:
    PlatinumCompactButton(
        const QString &label,
        const QString &iconName,
        bool hasArrow = false,
        QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_label;
    QPixmap m_iconPm;
    bool m_hasArrow = false;
};

class PlatinumMiniIconButton : public QPushButton {
    Q_OBJECT

public:
    PlatinumMiniIconButton(const QString &iconName, const QString &tooltip, QWidget *parent = nullptr);

    void setIconName(const QString &iconName);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPixmap m_iconPm;
};

class NetzacThrobber : public QPushButton {
    Q_OBJECT

public:
    explicit NetzacThrobber(QWidget *parent = nullptr);

    void setLoading(bool loading);
    void setCompact(bool compact);
    void setInteractive(bool interactive);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void advanceFrame();

private:
    bool m_animating = false;
    bool m_compact = false;
    bool m_interactive = true;
    int m_frame = 0;
    QTimer m_timer;
};

class NetzacSplashScreen : public QWidget {
    Q_OBJECT

public:
    explicit NetzacSplashScreen(QScreen *targetScreen = nullptr, QWidget *parent = nullptr);
    ~NetzacSplashScreen() override;
    void centerOnScreen(QScreen *targetScreen = nullptr);

public slots:
    void showSplash();
    void hideSplash();
    void closeSplash();

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private slots:
    void advanceFrame();

private:
    void paintSplash(QPainter &painter, int w, int h) const;

    int m_frame = 0;
    QPointer<QScreen> m_targetScreen;
    QTimer m_timer;
    std::unique_ptr<WaylandLayerSplash> m_waylandSplash;
};

class PlatinumDropArrowButton : public QPushButton {
    Q_OBJECT

public:
    explicit PlatinumDropArrowButton(QWidget *parent = nullptr);

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_hovered = false;
};

class PlatinumPopupButton : public QPushButton {
    Q_OBJECT

public:
    explicit PlatinumPopupButton(QWidget *parent = nullptr);

    void addItem(const QString &label, const QVariant &data);
    void setCurrentData(const QVariant &data);
    void setCurrentIndex(int index);
    QVariant currentData() const;
    int currentIndex() const { return m_currentIndex; }

signals:
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void showPopup();

private:
    struct Item {
        QString label;
        QVariant data;
    };

    QVector<Item> m_items;
    int m_currentIndex = -1;
};

class PlatinumComboBox : public QComboBox {
    Q_OBJECT

public:
    explicit PlatinumComboBox(QWidget *parent = nullptr);

    void showPopup() override;
    void hidePopup() override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_popupOpen = false;
};

class PlatinumLocationBar : public QWidget {
    Q_OBJECT

public:
    explicit PlatinumLocationBar(const QStringList &initialUrls, QWidget *parent = nullptr);
    ~PlatinumLocationBar() override;

    void setText(const QString &text);
    QString text() const;
    void setPageIcon(const QIcon &icon);
    void setUrls(const QStringList &urls);
    void recordUrl(const QString &url);
    void setReadOnly(bool readOnly);
    bool isReadOnly() const;
    void focusAndSelect();
    bool hasInputFocus() const;

signals:
    void urlSubmitted(const QString &url);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void openDropdown();
    void updateCompletions(const QString &typed);

private:
    void ensureCompletionPopup();
    void hideCompletions();
    void applyHighlightedCompletion(int row);
    void pickUrl(const QString &url);

    QStringList m_urls;
    QLineEdit *m_edit = nullptr;
    QAction *m_pageIconAction = nullptr;
    PlatinumDropArrowButton *m_dropBtn = nullptr;
    QPointer<QFrame> m_completionFrame;
    QListWidget *m_completionList = nullptr;
    QPointer<QWidget> m_observedWindow;
    bool m_selectAllOnMouseUp = false;
    bool m_suppressInline = false;
    QString m_inlineTargetUrl;
    QString m_inlineCompletedText;
};

class ToolbarGrip : public QWidget {
    Q_OBJECT

public:
    explicit ToolbarGrip(const QString &tooltip, QWidget *parent = nullptr);

    void setCollapsed(bool collapsed);

signals:
    void toggled();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_collapsed = false;
};

class CollapsedToolbarStrip : public QWidget {
    Q_OBJECT

public:
    explicit CollapsedToolbarStrip(const QString &title, QWidget *parent = nullptr);

signals:
    void clicked();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
};

class CollapsibleToolbar : public QWidget {
    Q_OBJECT

public:
    CollapsibleToolbar(const QString &title, QWidget *body, QWidget *parent = nullptr);

public slots:
    void toggleCollapsed();
    void setCollapsed(bool collapsed);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QWidget *m_body = nullptr;
    QWidget *m_expandedRow = nullptr;
    ToolbarGrip *m_grip = nullptr;
    CollapsedToolbarStrip *m_collapsedBar = nullptr;
    bool m_collapsed = false;
};

class PlatinumViewportFrame : public QFrame {
    Q_OBJECT

public:
    explicit PlatinumViewportFrame(QWidget *child, QWidget *parent = nullptr);

    void setBorderless(bool borderless);
    bool isBorderless() const { return m_borderless; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_borderless = false;
};

class SlideChromeContainer : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal revealProgress READ revealProgress WRITE setRevealProgress)

public:
    enum class Edge {
        Top,
        Bottom,
        Left,
        Right,
    };

    explicit SlideChromeContainer(Edge edge, QWidget *parent = nullptr);

    QWidget *contentWidget() const { return m_content; }
    QVBoxLayout *contentLayout() const { return m_contentLayout; }
    void addWidget(QWidget *widget);
    void removeWidget(QWidget *widget);

    void slideTo(bool visible, int durationMs = 260);
    void resetImmediate(bool visible = true);
    bool isHiddenOrHiding() const;

    qreal revealProgress() const { return m_progress; }
    void setRevealProgress(qreal progress);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool isHorizontal() const { return m_edge == Edge::Left || m_edge == Edge::Right; }
    int naturalContentExtent() const;
    void updateContentGeometry();

    Edge m_edge;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QPropertyAnimation *m_anim = nullptr;
    qreal m_progress = 1.0;
    int m_capturedExtent = 0;
    bool m_animating = false;
    bool m_targetVisible = true;
};

class PlatinumProgressBar : public QWidget {
    Q_OBJECT

public:
    explicit PlatinumProgressBar(QWidget *parent = nullptr);

    void setRange(int minimum, int maximum);
    void setValue(int value);
    void setIndeterminate(bool indeterminate);
    int value() const { return m_value; }

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void advanceStripe();

private:
    int m_min = 0;
    int m_max = 100;
    int m_value = 0;
    bool m_indeterminate = false;
    int m_stripeOffset = 0;
    QTimer m_indeterminateTimer;
};

class ElidingStatusLabel : public QLabel {
    Q_OBJECT

public:
    explicit ElidingStatusLabel(const QString &text = QString(), QWidget *parent = nullptr);

    void setStatusText(const QString &text);
    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_fullText;
};

class PlatinumTabBar : public QWidget {
    Q_OBJECT

public:
    enum class TabStyle {
        IE45Left,
        ChromeTop,
    };

    static constexpr const char *kTabMimeType = "application/x-zacos9-netzac-tab";

    explicit PlatinumTabBar(QWidget *parent = nullptr);

    void setTabStyle(TabStyle style);
    TabStyle tabStyle() const { return m_style; }

    void setCollapsed(bool collapsed);
    bool isCollapsed() const { return m_collapsed; }

    int addTab(const QString &title);
    int insertTab(int index, const QString &title);
    void removeTab(int index);
    void moveTab(int from, int to);
    void setCurrentIndex(int index);
    int currentIndex() const { return m_currentIndex; }
    int count() const { return int(m_tabs.size()); }

    void setTabTitle(int index, const QString &title);
    void setTabUrl(int index, const QString &url);
    void setTabLoading(int index, bool loading);
    void setTabIcon(int index, const QIcon &icon);

    static PlatinumTabBar *activeDragSource();
    static bool isTabDragMime(const QMimeData *mime);
    int dropIndexForPos(const QPoint &pos) const;
    void setExternalDropIndex(int index);
    void clearExternalDropIndex();
    bool acceptExternalDrop(const QPoint &pos);

signals:
    void currentChanged(int index);
    void tabCloseRequested(int index);
    void newTabRequested();
    void collapsedChanged(bool collapsed);
    void tabMoveRequested(int from, int to);
    void tabDetachRequested(int index, const QPoint &globalPos);
    void tabTransferRequested(int index, PlatinumTabBar *targetBar, int targetInsertIndex);
    void tabContextMenuRequested(int index, const QPoint &globalPos);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    struct TabItem {
        QString title;
        QString url;
        bool loading = false;
        QIcon icon;
    };

    struct TabGeometry {
        QRect tabRect;
        QRect closeRect;
    };

    QVector<TabGeometry> computeTabGeometries(QRect *outNewTabRect, QRect *outToggleRect = nullptr) const;
    int insertionIndexAt(const QVector<TabGeometry> &geoms, const QPoint &pos) const;
    void updateGeometryConstraints();
    void startTabDrag(int from);

    TabStyle m_style = TabStyle::IE45Left;
    bool m_collapsed = false;
    QVector<TabItem> m_tabs;
    int m_currentIndex = -1;
    int m_hoveredTab = -1;
    int m_hoveredClose = -1;
    bool m_hoveredNewTab = false;
    bool m_hoveredCollapse = false;
    QPixmap m_pageIcon;

    int m_pressTab = -1;
    QPoint m_pressPos;
    bool m_dragging = false;
    int m_dropIndex = -1;
    int m_externalDropIndex = -1;
};

class PlatinumSitesSidebarRail : public QWidget {
    Q_OBJECT

public:
    struct Item {
        QString title;
        QString url;
    };

    explicit PlatinumSitesSidebarRail(QWidget *parent = nullptr);

    void setItems(const QVector<Item> &items);
    const QVector<Item> &items() const { return m_items; }

    void setExpanded(bool expanded);
    bool isExpanded() const { return m_expanded; }

    void setActiveIndex(int index);
    int activeIndex() const { return m_activeIndex; }

signals:
    void toggleExpandedRequested();
    void itemClicked(int index);
    void configureRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void computeGeometries(
        QRect *outToggleRect,
        QRect *outConfigRect,
        QVector<QRect> *outTabRects) const;

    QVector<Item> m_items;
    bool m_expanded = false;
    int m_activeIndex = -1;
    int m_hoveredTab = -1;
    bool m_hoveredToggle = false;
    bool m_hoveredConfig = false;
};
