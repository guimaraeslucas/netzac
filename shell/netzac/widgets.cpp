#include "widgets.h"

#include "i18n.h"
#include "netzac_version.h"
#include "platinum.h"
#include "waylandsplash.h"
#include "zacos9theme.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCursor>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPointer>
#include <QPolygon>
#include <QPropertyAnimation>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QtMath>
#include <QStyle>
#include <QStyleOptionButton>
#include <QVBoxLayout>
#include <QWindow>

#if defined(Q_OS_WIN)
// Windows substitutes a different font for "ZacOS 9 Views" whose glyphs render
// tighter/smaller than on X11, so navigation labels get extra points there.
static constexpr int kNavLabelSize = 9;
#else
static constexpr int kNavLabelSize = 9;
#endif

PlatinumNavButton::PlatinumNavButton(const QString &label, const QString &iconName, QWidget *parent)
    : QPushButton(parent)
    , m_label(label)
    , m_iconPm(makeNavIcon(iconName, 20))
    , m_disabledPm(makeDisabledPixmap(m_iconPm))
{
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(350);
    connect(&m_holdTimer, &QTimer::timeout, this, &PlatinumNavButton::onHoldTimeout);

    setFixedSize(54, 44);
    setFocusPolicy(Qt::NoFocus);
    setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), kNavLabelSize));
}

void PlatinumNavButton::setShowText(bool show)
{
    if (m_showText == show)
        return;
    m_showText = show;
    if (m_showText)
        setFixedSize(54, 44);
    else
        setFixedSize(30, 28);
    update();
}

void PlatinumNavButton::setHistoryMenuProvider(HistoryMenuProvider provider)
{
    m_historyMenuProvider = std::move(provider);
    update();
}

void PlatinumNavButton::setIconName(const QString &iconName)
{
    m_iconPm = makeNavIcon(iconName, 20);
    m_disabledPm = makeDisabledPixmap(m_iconPm);
    update();
}

void PlatinumNavButton::showHistoryPopup()
{
    if (!m_historyMenuProvider || !isEnabled())
        return;

    QMenu menu(this);
    m_historyMenuProvider(menu);
    if (!menu.isEmpty()) {
        m_holdTriggered = true;
        menu.exec(mapToGlobal(QPoint(0, height())));
    }
    setDown(false);
    update();
}

void PlatinumNavButton::onHoldTimeout()
{
    showHistoryPopup();
}

void PlatinumNavButton::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton && m_historyMenuProvider && isEnabled()) {
        showHistoryPopup();
        event->accept();
        return;
    }
    m_holdTriggered = false;
    if (event->button() == Qt::LeftButton && m_historyMenuProvider && isEnabled())
        m_holdTimer.start();
    QPushButton::mousePressEvent(event);
}

void PlatinumNavButton::mouseReleaseEvent(QMouseEvent *event)
{
    m_holdTimer.stop();
    if (m_holdTriggered) {
        m_holdTriggered = false;
        setDown(false);
        update();
        event->accept();
        return;
    }
    QPushButton::mouseReleaseEvent(event);
}

void PlatinumNavButton::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QPushButton::enterEvent(event);
}

void PlatinumNavButton::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    QPushButton::leaveEvent(event);
}

void PlatinumNavButton::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const bool pressed = isDown() || isChecked();
    drawPlatinumBevelButton(
        painter, rect(), palette(), isEnabled(), pressed, m_hovered, this);

    const int offset = pressed ? 1 : 0;
    const QPixmap &pm = isEnabled() ? m_iconPm : m_disabledPm;
    const int ix = (width() - pm.width()) / 2 + offset;
    const int iy = m_showText ? (5 + offset) : ((height() - pm.height()) / 2 + offset);
    painter.drawPixmap(ix, iy, pm);

    const QPalette::ColorGroup group = isEnabled() ? QPalette::Normal : QPalette::Disabled;
    const QColor textColor = palette().color(group, QPalette::ButtonText);

    if (m_showText) {
        painter.setFont(font());
        painter.setPen(textColor);
        const QRect textRect(2 + offset, 26 + offset, width() - 4, 14);
        painter.drawText(textRect, Qt::AlignCenter, m_label);
    }

    if (m_historyMenuProvider) {
        const int tx = width() - 9 + offset;
        const int ty = height() - 7 + offset;
        painter.setBrush(textColor);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygon({
            QPoint(tx, ty),
            QPoint(tx + 5, ty),
            QPoint(tx + 2, ty + 3),
        }));
    }
}

PlatinumCompactButton::PlatinumCompactButton(
    const QString &label,
    const QString &iconName,
    bool hasArrow,
    QWidget *parent)
    : QPushButton(parent)
    , m_label(label)
    , m_iconPm(makeMiniIcon(iconName, 14))
    , m_hasArrow(hasArrow)
{
    setFocusPolicy(Qt::NoFocus);
    setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 9));
    setFixedHeight(22);
    const QFontMetrics fm = fontMetrics();
    const int w = 8 + m_iconPm.width() + 4 + fm.horizontalAdvance(label)
        + (hasArrow ? 12 : 6);
    setFixedWidth(qMax(44, w));
}

void PlatinumCompactButton::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    if (activeUiTheme() == NetzacPreferences::UiTheme::Platinum
        && palette().color(QPalette::Window) != QColor(0xDD, 0xDD, 0xDD)) {
        drawZacos9PushButtonBevel(painter, rect(), palette(), isEnabled(), isDown(), false);
    } else {
        QStyleOptionButton opt;
        initStyleOption(&opt);
        opt.text.clear();
        opt.icon = QIcon();
        style()->drawControl(QStyle::CE_PushButtonBevel, &opt, &painter, this);
    }

    const int offset = isDown() ? 1 : 0;
    int x = 5 + offset;
    const int iy = (height() - m_iconPm.height()) / 2 + offset;
    painter.drawPixmap(x, iy, m_iconPm);
    x += m_iconPm.width() + 4;

    const QPalette::ColorGroup group = isEnabled() ? QPalette::Normal : QPalette::Disabled;
    const bool zacosPressed = isDown() && isEnabled()
        && (activeUiTheme() == NetzacPreferences::UiTheme::Zacos9
            || activeUiTheme() == NetzacPreferences::UiTheme::Platinum);
    const QColor fg = zacosPressed
        ? QColor(Qt::white)
        : palette().color(group, QPalette::ButtonText);

    painter.setFont(font());
    painter.setPen(fg);
    const int textW = width() - x - (m_hasArrow ? 12 : 4);
    painter.drawText(
        QRect(x, offset, textW, height()),
        Qt::AlignVCenter | Qt::AlignLeft,
        m_label);

    if (m_hasArrow) {
        const int ax = width() - 9 + offset;
        const int ay = height() / 2 - 1 + offset;
        painter.setBrush(fg);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygon({
            QPoint(ax, ay),
            QPoint(ax + 5, ay),
            QPoint(ax + 2, ay + 3),
        }));
    }
}

PlatinumMiniIconButton::PlatinumMiniIconButton(
    const QString &iconName,
    const QString &tooltip,
    QWidget *parent)
    : QPushButton(parent)
    , m_iconPm(makeMiniIcon(iconName, 14))
{
    setFixedSize(20, 20);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(tooltip);
}

void PlatinumMiniIconButton::setIconName(const QString &iconName)
{
    m_iconPm = makeMiniIcon(iconName, 14);
    update();
}

void PlatinumMiniIconButton::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    if (activeUiTheme() == NetzacPreferences::UiTheme::Platinum
        && palette().color(QPalette::Window) != QColor(0xDD, 0xDD, 0xDD)) {
        drawZacos9PushButtonBevel(painter, rect(), palette(), isEnabled(), isDown(), false);
    } else {
        QStyleOptionButton opt;
        initStyleOption(&opt);
        opt.text.clear();
        opt.icon = QIcon();
        style()->drawControl(QStyle::CE_PushButtonBevel, &opt, &painter, this);
    }

    const int offset = isDown() ? 1 : 0;
    const int ix = (width() - m_iconPm.width()) / 2 + offset;
    const int iy = (height() - m_iconPm.height()) / 2 + offset;
    painter.drawPixmap(ix, iy, m_iconPm);
}

NetzacThrobber::NetzacThrobber(QWidget *parent)
    : QPushButton(parent)
{
    setFixedSize(44, 44);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(ztr("Netzac Home"));
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &NetzacThrobber::advanceFrame);
}

void NetzacThrobber::setCompact(bool compact)
{
    if (m_compact == compact)
        return;
    m_compact = compact;
    setFixedSize(m_compact ? QSize(28, 28) : QSize(44, 44));
    update();
}

void NetzacThrobber::setInteractive(bool interactive)
{
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    setAttribute(Qt::WA_TransparentForMouseEvents, !interactive);
    update();
}

void NetzacThrobber::setLoading(bool loading)
{
    if (loading == m_animating)
        return;
    m_animating = loading;
    if (loading) {
        m_timer.start();
    } else {
        m_timer.stop();
        m_frame = 0;
    }
    update();
}

void NetzacThrobber::advanceFrame()
{
    m_frame = (m_frame + 1) % 48;
    update();
}

void paintNetzacThrobberEmblem(
    QPainter &painter,
    const QRect &inner,
    int frame,
    bool animating,
    int textOffset)
{
    if (inner.width() <= 2 || inner.height() <= 2)
        return;

    painter.save();
    painter.setClipRect(inner);

    // 1. Deep cosmic starry-night sky
    QLinearGradient skyGrad(inner.left(), inner.top(), inner.left(), inner.bottom());
    skyGrad.setColorAt(0.0, QColor(QStringLiteral("#020510")));
    skyGrad.setColorAt(0.48, QColor(QStringLiteral("#051326")));
    skyGrad.setColorAt(0.75, QColor(QStringLiteral("#0c2f42")));
    skyGrad.setColorAt(1.0, QColor(QStringLiteral("#020710")));
    painter.fillRect(inner, skyGrad);

    // 2. Subtle starry sky in upper ~64% of the frame
    struct StarSpec {
        qreal nx;
        qreal ny;
        int phase;
        bool bright;
    };
    static constexpr StarSpec kStars[] = {
        {0.16, 0.14, 0, false}, {0.34, 0.10, 8, true},  {0.62, 0.12, 16, false},
        {0.82, 0.16, 24, true}, {0.22, 0.28, 32, true}, {0.48, 0.24, 40, false},
        {0.73, 0.29, 12, false},{0.90, 0.34, 28, false},{0.12, 0.44, 20, false},
        {0.39, 0.42, 36, true}, {0.66, 0.46, 4, false}, {0.84, 0.52, 44, true},
    };
    for (const StarSpec &st : kStars) {
        const int sx = inner.left() + qRound(st.nx * inner.width());
        const int sy = inner.top() + qRound(st.ny * inner.height());
        QColor starCol;
        if (animating) {
            const int step = (frame + st.phase) % 48;
            const int dist = qAbs(step - 24);
            if (dist > 18)
                starCol = QColor(QStringLiteral("#e6f7ff"));
            else if (dist > 10)
                starCol = QColor(QStringLiteral("#85b8cc"));
            else
                starCol = QColor(QStringLiteral("#365d73"));
        } else {
            starCol = st.bright
                ? QColor(QStringLiteral("#9ccfe0"))
                : QColor(QStringLiteral("#467388"));
        }
        painter.setPen(starCol);
        painter.drawPoint(sx, sy);
    }

    // 3. Subtle streaking comets under the starry sky while navigating
    if (animating) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        struct CometSpec {
            qreal startX;
            qreal startY;
            int offset;
            qreal tailLen;
        };
        static constexpr CometSpec kComets[] = {
            {0.94, 0.12, 0, 0.24},
            {1.04, 0.26, 12, 0.20},
            {0.78, 0.06, 24, 0.22},
            {1.06, 0.40, 36, 0.18},
        };
        const qreal strokeW = qMax<qreal>(1.1, inner.width() * 0.032);
        for (const CometSpec &cm : kComets) {
            const qreal t = qreal((frame + cm.offset) % 48) / 48.0;
            qreal fade = 1.0;
            if (t < 0.15)
                fade = t / 0.15;
            else if (t > 0.85)
                fade = (1.0 - t) / 0.15;
            fade = qBound<qreal>(0.0, fade, 1.0);

            const qreal hx = inner.left() + (cm.startX - 1.15 * t) * inner.width();
            const qreal hy = inner.top() + (cm.startY + 0.56 * t) * inner.height();
            const qreal tx = hx + cm.tailLen * inner.width();
            const qreal ty = hy - cm.tailLen * 0.49 * inner.height();

            QLinearGradient tailGrad(hx, hy, tx, ty);
            tailGrad.setColorAt(0.0, QColor(200, 246, 255, int(205 * fade)));
            tailGrad.setColorAt(0.45, QColor(100, 200, 230, int(90 * fade)));
            tailGrad.setColorAt(1.0, QColor(40, 120, 160, 0));

            painter.setPen(QPen(QBrush(tailGrad), strokeW, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(hx, hy), QPointF(tx, ty));

            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, int(235 * fade)));
            const qreal r = strokeW * 0.68;
            painter.drawEllipse(QPointF(hx, hy), r, r);
        }
        painter.restore();
    }

    // 4. Darker curved planet ground / horizon at the bottom
    const int horizonTop = inner.top() + qRound(inner.height() * 0.67);
    const QRect domeRect(
        inner.left() - inner.width() / 3,
        horizonTop,
        inner.width() + (inner.width() * 2) / 3,
        inner.height());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient groundGrad(0, horizonTop, 0, inner.bottom());
    groundGrad.setColorAt(0.0, QColor(QStringLiteral("#0a2530")));
    groundGrad.setColorAt(0.4, QColor(QStringLiteral("#05131c")));
    groundGrad.setColorAt(1.0, QColor(QStringLiteral("#02060c")));
    painter.setPen(Qt::NoPen);
    painter.setBrush(groundGrad);
    painter.drawEllipse(domeRect);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(QStringLiteral("#3c8d94")), 1));
    painter.drawArc(domeRect, 20 * 16, 140 * 16);
    painter.setPen(QPen(QColor(QStringLiteral("#78d4d8")), 1));
    painter.drawArc(domeRect.adjusted(0, 1, 0, 1), 45 * 16, 90 * 16);
    painter.restore();

    // 5. Monumental serif "Z" grounded squarely on the dark horizon
#if defined(Q_OS_WIN)
    QFont nFont(QStringLiteral("Times New Roman"));
#else
    QFont nFont(QStringLiteral("Nimbus Roman"));
#endif
    nFont.setPixelSize(qMax(14, qRound(inner.height() * 0.74)));
    nFont.setBold(true);
    painter.setFont(nFont);
    const QFontMetrics fm(nFont);
    const QRect zRect(
        inner.left(),
        inner.top(),
        inner.width(),
        qMax(1, (horizonTop - inner.top()) + fm.descent() + 3));
    painter.setPen(QColor(QStringLiteral("#000000")));
    painter.drawText(
        zRect.translated(1 + textOffset, 1 + textOffset),
        Qt::AlignHCenter | Qt::AlignBottom,
        QStringLiteral("Z"));
    painter.setPen(QColor(QStringLiteral("#ffffff")));
    painter.drawText(
        zRect.translated(textOffset, textOffset),
        Qt::AlignHCenter | Qt::AlignBottom,
        QStringLiteral("Z"));

    painter.restore();
}

void NetzacThrobber::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const bool showDown = m_interactive && isDown();
    const bool showHover = m_interactive && underMouse();
    drawPlatinumBevelButton(
        painter, rect(), palette(), isEnabled(), showDown, showHover, this);

    const QRect inner = rect().adjusted(4, 4, -4, -4);
    if (inner.width() <= 2 || inner.height() <= 2)
        return;

    painter.setPen(QColor(QStringLiteral("#000000")));
    painter.drawRect(inner.adjusted(-1, -1, 0, 0));

    paintNetzacThrobberEmblem(painter, inner, m_frame, m_animating, showDown ? 1 : 0);
}

PlatinumDropArrowButton::PlatinumDropArrowButton(QWidget *parent)
    : QPushButton(parent)
{
    setFixedSize(20, 22);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(ztr("Show location history"));
}

void PlatinumDropArrowButton::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QPushButton::enterEvent(event);
}

void PlatinumDropArrowButton::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    QPushButton::leaveEvent(event);
}

void PlatinumDropArrowButton::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    drawPlatinumBevelButton(
        painter, rect(), palette(), isEnabled(), isDown(), m_hovered, this);

    const int offset = isDown() ? 1 : 0;
    const int cx = width() / 2 + offset;
    const int cy = height() / 2 - 1 + offset;
    painter.setBrush(palette().color(QPalette::ButtonText));
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(QPolygon({
        QPoint(cx - 4, cy - 1),
        QPoint(cx + 4, cy - 1),
        QPoint(cx, cy + 3),
    }));
}

PlatinumPopupButton::PlatinumPopupButton(QWidget *parent)
    : QPushButton(parent)
{
    setFixedHeight(24);
    setMinimumWidth(140);
    setFocusPolicy(Qt::StrongFocus);
    setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    connect(this, &QPushButton::clicked, this, &PlatinumPopupButton::showPopup);
}

void PlatinumPopupButton::addItem(const QString &label, const QVariant &data)
{
    m_items.append(Item{label, data});
    if (m_currentIndex < 0)
        m_currentIndex = 0;
    update();
}

void PlatinumPopupButton::setCurrentData(const QVariant &data)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).data == data) {
            setCurrentIndex(i);
            return;
        }
    }
}

void PlatinumPopupButton::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_items.size() || index == m_currentIndex)
        return;
    m_currentIndex = index;
    update();
    emit currentIndexChanged(m_currentIndex);
}

QVariant PlatinumPopupButton::currentData() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_items.size())
        return m_items.at(m_currentIndex).data;
    return {};
}

void PlatinumPopupButton::showPopup()
{
    if (m_items.isEmpty())
        return;

    QMenu menu(this);
    menu.setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    menu.setMinimumWidth(width());
    for (int i = 0; i < m_items.size(); ++i) {
        QAction *act = menu.addAction(m_items.at(i).label);
        act->setCheckable(true);
        act->setChecked(i == m_currentIndex);
        connect(act, &QAction::triggered, this, [this, i]() { setCurrentIndex(i); });
    }
    menu.exec(mapToGlobal(QPoint(0, height())));
}

namespace {

void drawPopupButtonControl(
    QPainter &painter,
    const QWidget *widget,
    const QRect &rect,
    const QPalette &palette,
    const QFont &font,
    const QString &label,
    bool enabled,
    bool down)
{
    const QPalette::ColorGroup group = enabled ? QPalette::Normal : QPalette::Disabled;
    const QColor textColor = palette.color(group, QPalette::ButtonText);

    if (activeUiTheme() == NetzacPreferences::UiTheme::Zacos9) {
        drawZacos9PopupButton(painter, rect, palette, enabled, down);
        painter.setFont(font);
        painter.setPen(textColor);
        const int textW = qMax(10, rect.width() - 29);
        const QString elided = painter.fontMetrics().elidedText(label, Qt::ElideRight, textW);
        painter.drawText(
            QRect(rect.left() + 8, rect.top(), textW, rect.height()),
            Qt::AlignVCenter | Qt::AlignLeft,
            elided);
        return;
    }

    QStyleOptionButton opt;
    if (widget)
        opt.initFrom(widget);
    else
        opt.palette = palette;
    opt.rect = rect;
    opt.text.clear();
    opt.icon = QIcon();
    if (enabled)
        opt.state |= QStyle::State_Enabled;
    else
        opt.state &= ~QStyle::State_Enabled;
    if (down)
        opt.state |= QStyle::State_Sunken;
    else
        opt.state &= ~QStyle::State_Sunken;

    QStyle *st = widget ? widget->style() : QApplication::style();
    st->drawControl(QStyle::CE_PushButtonBevel, &opt, &painter, widget);

    const int offset = down ? 1 : 0;
    const int textW = qMax(10, rect.width() - 32);

    painter.setFont(font);
    painter.setPen(textColor);
    const QString elided = painter.fontMetrics().elidedText(label, Qt::ElideRight, textW);
    painter.drawText(
        QRect(rect.left() + 10 + offset, rect.top() + offset, textW, rect.height()),
        Qt::AlignVCenter | Qt::AlignLeft,
        elided);

    const PlatinumColors c = platinumColors(palette);
    const int divX = rect.right() + 1 - 20 + offset;
    painter.setPen(c.dark);
    painter.drawLine(divX, rect.top() + 4, divX, rect.bottom() + 1 - 5);
    painter.setPen(c.light);
    painter.drawLine(divX + 1, rect.top() + 4, divX + 1, rect.bottom() + 1 - 5);

    const int cx = rect.right() + 1 - 10 + offset;
    const int cy = rect.top() + rect.height() / 2 + offset;
    painter.setBrush(textColor);
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(QPolygon({QPoint(cx - 3, cy - 2), QPoint(cx + 3, cy - 2), QPoint(cx, cy - 5)}));
    painter.drawPolygon(QPolygon({QPoint(cx - 3, cy + 2), QPoint(cx + 3, cy + 2), QPoint(cx, cy + 5)}));
}

QStringList builtinAboutCompletionUrls()
{
    return {
        QStringLiteral("about:netzac"),
        QStringLiteral("about:terminal"),
        QStringLiteral("about:welcome"),
        QStringLiteral("about:help"),
        QStringLiteral("about:mail"),
        QStringLiteral("about:chat"),
        QStringLiteral("about:git"),
    };
}

}  // namespace

void PlatinumPopupButton::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const QString label = (m_currentIndex >= 0 && m_currentIndex < m_items.size())
        ? m_items.at(m_currentIndex).label
        : QString();
    drawPopupButtonControl(
        painter,
        this,
        rect(),
        palette(),
        font(),
        label,
        isEnabled(),
        isDown());
}

PlatinumComboBox::PlatinumComboBox(QWidget *parent)
    : QComboBox(parent)
{
    setFixedHeight(24);
    setFocusPolicy(Qt::StrongFocus);
    const QFont sysFont = zacosFont(QStringLiteral("ZacOS 9 System"), 12);
    setFont(sysFont);
    if (QAbstractItemView *v = view())
        v->setFont(sysFont);
}

void PlatinumComboBox::showPopup()
{
    m_popupOpen = true;
    update();
    QComboBox::showPopup();
}

void PlatinumComboBox::hidePopup()
{
    QComboBox::hidePopup();
    m_popupOpen = false;
    update();
}

void PlatinumComboBox::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const bool popupVisible = m_popupOpen || (view() && view()->isVisible());
    drawPopupButtonControl(
        painter,
        this,
        rect(),
        palette(),
        font(),
        currentText(),
        isEnabled(),
        popupVisible);
}

PlatinumLocationBar::PlatinumLocationBar(const QStringList &initialUrls, QWidget *parent)
    : QWidget(parent)
    , m_urls(initialUrls)
{
    setFixedHeight(22);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(1);

    m_edit = new QLineEdit(this);
    m_edit->setFixedHeight(22);
    m_edit->setMinimumWidth(80);
    m_edit->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    m_edit->installEventFilter(this);
    m_pageIconAction = m_edit->addAction(QIcon(), QLineEdit::TrailingPosition);
    m_pageIconAction->setVisible(false);
    connect(m_edit, &QLineEdit::textEdited, this, &PlatinumLocationBar::updateCompletions);
    connect(m_edit, &QLineEdit::returnPressed, this, [this]() {
        if (m_edit->isReadOnly())
            return;
        QString target;
        if (m_completionFrame && m_completionFrame->isVisible() && m_completionList) {
            if (QListWidgetItem *cur = m_completionList->currentItem())
                target = cur->data(Qt::UserRole).toString();
        }
        if (target.isEmpty() && !m_inlineTargetUrl.isEmpty()
            && m_edit->text() == m_inlineCompletedText) {
            target = m_inlineTargetUrl;
        }
        if (target.isEmpty())
            target = m_edit->text();
        hideCompletions();
        m_inlineTargetUrl.clear();
        m_inlineCompletedText.clear();
        emit urlSubmitted(target);
    });
    lay->addWidget(m_edit, 1);

    m_dropBtn = new PlatinumDropArrowButton(this);
    connect(m_dropBtn, &QPushButton::clicked, this, &PlatinumLocationBar::openDropdown);
    lay->addWidget(m_dropBtn);
}

PlatinumLocationBar::~PlatinumLocationBar()
{
    hideCompletions();
    if (m_observedWindow)
        m_observedWindow->removeEventFilter(this);
    delete m_completionFrame;
}

void PlatinumLocationBar::setText(const QString &text)
{
    hideCompletions();
    m_suppressInline = false;
    m_inlineTargetUrl.clear();
    m_inlineCompletedText.clear();
    m_edit->setText(text);
}

QString PlatinumLocationBar::text() const
{
    return m_edit->text();
}

void PlatinumLocationBar::setPageIcon(const QIcon &icon)
{
    if (!m_pageIconAction)
        return;
    if (icon.isNull()) {
        m_pageIconAction->setIcon(QIcon());
        m_pageIconAction->setVisible(false);
        return;
    }
    QPixmap pm = icon.pixmap(16, 16);
    if (pm.isNull()) {
        m_pageIconAction->setIcon(QIcon());
        m_pageIconAction->setVisible(false);
        return;
    }
    if (pm.width() > 16 || pm.height() > 16)
        pm = pm.scaled(16, 16, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_pageIconAction->setIcon(QIcon(pm));
    m_pageIconAction->setVisible(true);
}

void PlatinumLocationBar::setUrls(const QStringList &urls)
{
    m_urls = urls;
}

void PlatinumLocationBar::recordUrl(const QString &url)
{
    const QString clean = url.trimmed();
    if (clean.isEmpty())
        return;
    m_urls.removeAll(clean);
    m_urls.prepend(clean);
}

void PlatinumLocationBar::setReadOnly(bool readOnly)
{
    if (readOnly)
        hideCompletions();
    m_edit->setReadOnly(readOnly);
    m_dropBtn->setEnabled(!readOnly);
    m_dropBtn->setVisible(!readOnly);
}

bool PlatinumLocationBar::isReadOnly() const
{
    return m_edit->isReadOnly();
}

void PlatinumLocationBar::focusAndSelect()
{
    if (!m_edit || m_edit->isReadOnly())
        return;
    m_selectAllOnMouseUp = false;
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
}

bool PlatinumLocationBar::hasInputFocus() const
{
    return m_edit && m_edit->hasFocus();
}

void PlatinumLocationBar::ensureCompletionPopup()
{
    QWidget *topWin = window();
    if (!topWin)
        return;

    if (m_completionFrame) {
        if (m_completionFrame->parentWidget() != topWin)
            m_completionFrame->setParent(topWin);
        return;
    }

    m_completionFrame = new QFrame(topWin);
    m_completionFrame->setAutoFillBackground(true);
    m_completionFrame->setFocusPolicy(Qt::NoFocus);
    m_completionFrame->setFrameShape(QFrame::Box);
    m_completionFrame->setFrameShadow(QFrame::Plain);
    m_completionFrame->setLineWidth(1);

    auto *lay = new QVBoxLayout(m_completionFrame);
    lay->setContentsMargins(1, 1, 1, 1);
    lay->setSpacing(0);

    m_completionList = new QListWidget(m_completionFrame);
    m_completionList->setFocusPolicy(Qt::NoFocus);
    m_completionList->setFrameShape(QFrame::NoFrame);
    m_completionList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_completionList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_completionList->setUniformItemSizes(true);
    m_completionList->setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
    connect(m_completionList, &QListWidget::itemPressed, this, [this](QListWidgetItem *item) {
        if (!item)
            return;
        const QString url = item->data(Qt::UserRole).toString();
        hideCompletions();
        if (!url.isEmpty())
            pickUrl(url);
    });
    lay->addWidget(m_completionList);
}

void PlatinumLocationBar::hideCompletions()
{
    if (m_completionFrame && m_completionFrame->isVisible())
        m_completionFrame->hide();
    if (m_completionList)
        m_completionList->clearSelection();
}

void PlatinumLocationBar::applyHighlightedCompletion(int row)
{
    if (!m_completionList || row < 0 || row >= m_completionList->count())
        return;
    m_completionList->setCurrentRow(row);
    if (QListWidgetItem *item = m_completionList->item(row)) {
        const QString url = item->data(Qt::UserRole).toString();
        if (!url.isEmpty()) {
            const QSignalBlocker blocker(m_edit);
            m_edit->setText(url);
            m_edit->setCursorPosition(url.size());
            m_inlineTargetUrl.clear();
            m_inlineCompletedText.clear();
        }
    }
}

void PlatinumLocationBar::updateCompletions(const QString &typed)
{
    if (!m_edit || m_edit->isReadOnly() || !m_edit->hasFocus()) {
        hideCompletions();
        return;
    }

    const bool suppressNow = m_suppressInline;
    m_suppressInline = false;
    m_inlineTargetUrl.clear();
    m_inlineCompletedText.clear();

    const QString query = typed.trimmed();
    if (query.isEmpty()) {
        hideCompletions();
        return;
    }

    QStringList candidates;
    candidates.reserve(m_urls.size() + 8);
    auto appendUnique = [&candidates](const QString &u) {
        if (!u.isEmpty() && !candidates.contains(u))
            candidates.append(u);
    };
    for (const QString &u : m_urls)
        appendUnique(u);
    for (const QString &u : builtinAboutCompletionUrls())
        appendUnique(u);

    QStringList tier1;
    QStringList tier2;
    QStringList tier3;
    QString inlineUrl;
    QString inlineRemainder;

    const auto stripScheme = [](const QString &u) -> QString {
        if (u.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
            return u.mid(8);
        if (u.startsWith(QLatin1String("http://"), Qt::CaseInsensitive))
            return u.mid(7);
        return QString();
    };

    for (const QString &cand : candidates) {
        if (cand.startsWith(query, Qt::CaseInsensitive)) {
            tier1.append(cand);
            if (inlineUrl.isEmpty() && cand.size() > query.size()) {
                inlineUrl = cand;
                inlineRemainder = cand.mid(query.size());
            }
            continue;
        }
        const QString noScheme = stripScheme(cand);
        if (!noScheme.isEmpty()) {
            if (noScheme.startsWith(query, Qt::CaseInsensitive)) {
                tier2.append(cand);
                if (inlineUrl.isEmpty() && noScheme.size() > query.size()) {
                    inlineUrl = cand;
                    inlineRemainder = noScheme.mid(query.size());
                }
                continue;
            }
            if (noScheme.startsWith(QLatin1String("www."), Qt::CaseInsensitive)) {
                const QString noWww = noScheme.mid(4);
                if (noWww.startsWith(query, Qt::CaseInsensitive)) {
                    tier2.append(cand);
                    if (inlineUrl.isEmpty() && noWww.size() > query.size()) {
                        inlineUrl = cand;
                        inlineRemainder = noWww.mid(query.size());
                    }
                    continue;
                }
            }
        }
        if (cand.contains(query, Qt::CaseInsensitive))
            tier3.append(cand);
    }

    QStringList matches;
    matches.reserve(8);
    for (const QStringList *tier : {&tier1, &tier2, &tier3}) {
        for (const QString &m : *tier) {
            matches.append(m);
            if (matches.size() >= 8)
                break;
        }
        if (matches.size() >= 8)
            break;
    }

    if (matches.isEmpty()) {
        hideCompletions();
        return;
    }

    if (!suppressNow
        && !inlineUrl.isEmpty()
        && !inlineRemainder.isEmpty()
        && typed == query
        && m_edit->cursorPosition() == typed.size()) {
        const QString completed = typed + inlineRemainder;
        const QSignalBlocker blocker(m_edit);
        m_edit->setText(completed);
        m_edit->setSelection(typed.size(), inlineRemainder.size());
        m_inlineTargetUrl = inlineUrl;
        m_inlineCompletedText = completed;
    }

    ensureCompletionPopup();
    QWidget *topWin = window();
    if (!topWin || !m_completionFrame)
        return;
    if (m_observedWindow != topWin) {
        if (m_observedWindow)
            m_observedWindow->removeEventFilter(this);
        m_observedWindow = topWin;
        m_observedWindow->installEventFilter(this);
    }

    const int popupW = qMax(width(), 240);
    const QFont menuFont = zacosFont(QStringLiteral("ZacOS 9 System"), 12);
    const QFontMetrics fm(menuFont);
    const int maxTextW = qMax(80, popupW - 24);

    m_completionList->clear();
    for (const QString &url : matches) {
        const QString label = fm.elidedText(url, Qt::ElideMiddle, maxTextW);
        auto *item = new QListWidgetItem(label, m_completionList);
        item->setData(Qt::UserRole, url);
        if (label != url)
            item->setToolTip(url);
    }

    const int rowH = qMax(20, m_completionList->sizeHintForRow(0));
    const QPoint localPos = mapTo(topWin, QPoint(0, height()));
    const int availH = qMax(rowH + 4, topWin->height() - localPos.y() - 4);
    const int maxRowsByHeight = qMax(1, (availH - 4) / rowH);
    const int visibleRows = qMin(qMin(8, int(matches.size())), maxRowsByHeight);
    const int totalH = visibleRows * rowH + 4;
    m_completionList->setFixedHeight(visibleRows * rowH + 2);
    m_completionFrame->setFixedSize(popupW, totalH);
    const int popupX = qBound(0, localPos.x(), qMax(0, topWin->width() - popupW));
    m_completionFrame->move(popupX, localPos.y());
    m_completionFrame->show();
    m_completionFrame->raise();
}

bool PlatinumLocationBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_observedWindow && m_observedWindow) {
        const auto t = event->type();
        if (t == QEvent::Move || t == QEvent::Resize || t == QEvent::WindowDeactivate || t == QEvent::Hide)
            hideCompletions();
        return QWidget::eventFilter(watched, event);
    }

    if (watched == m_edit) {
        if (event->type() == QEvent::FocusIn) {
            auto *fe = static_cast<QFocusEvent *>(event);
            if (fe->reason() == Qt::MouseFocusReason) {
                m_selectAllOnMouseUp = true;
                QTimer::singleShot(0, m_edit, &QLineEdit::selectAll);
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            if (m_selectAllOnMouseUp) {
                m_selectAllOnMouseUp = false;
                if (!m_edit->hasSelectedText())
                    m_edit->selectAll();
            }
        } else if (event->type() == QEvent::FocusOut) {
            m_selectAllOnMouseUp = false;
            hideCompletions();
        } else if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            const int key = ke->key();
            if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
                m_suppressInline = true;
                m_inlineTargetUrl.clear();
                m_inlineCompletedText.clear();
            } else {
                m_suppressInline = false;
            }

            const bool popupVisible = m_completionFrame && m_completionFrame->isVisible() && m_completionList;
            if (popupVisible && (key == Qt::Key_Down || key == Qt::Key_Up)) {
                const int count = m_completionList->count();
                if (count > 0) {
                    int row = m_completionList->currentRow();
                    if (key == Qt::Key_Down)
                        row = (row < 0 || row + 1 >= count) ? 0 : row + 1;
                    else
                        row = (row <= 0) ? count - 1 : row - 1;
                    applyHighlightedCompletion(row);
                    return true;
                }
            } else if (popupVisible && key == Qt::Key_Tab) {
                const int count = m_completionList->count();
                if (count > 0) {
                    const int row = m_completionList->currentRow() >= 0 ? m_completionList->currentRow() : 0;
                    applyHighlightedCompletion(row);
                    hideCompletions();
                    return true;
                }
            } else if (key == Qt::Key_Escape) {
                if (popupVisible || !m_inlineTargetUrl.isEmpty()) {
                    hideCompletions();
                    if (m_edit->hasSelectedText() && m_edit->text() == m_inlineCompletedText) {
                        const int selStart = m_edit->selectionStart();
                        if (selStart >= 0)
                            m_edit->setText(m_edit->text().left(selStart));
                    }
                    m_inlineTargetUrl.clear();
                    m_inlineCompletedText.clear();
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PlatinumLocationBar::openDropdown()
{
    hideCompletions();
    if (m_urls.isEmpty())
        return;

    QMenu menu(this);
    const QFont menuFont = zacosFont(QStringLiteral("ZacOS 9 System"), 12);
    menu.setFont(menuFont);
    const int maxMenuWidth = qMax(width(), 200);
    menu.setMinimumWidth(width());
    menu.setMaximumWidth(maxMenuWidth);
    const QFontMetrics fm(menuFont);
    const int maxTextWidth = qMax(80, maxMenuWidth - 48);
    const int limit = qMin(m_urls.size(), 20);
    for (int i = 0; i < limit; ++i) {
        const QString &url = m_urls.at(i);
        const QString label = fm.elidedText(url, Qt::ElideMiddle, maxTextWidth);
        QAction *act = menu.addAction(label);
        if (label != url)
            act->setToolTip(url);
        connect(act, &QAction::triggered, this, [this, url]() { pickUrl(url); });
    }
    menu.exec(mapToGlobal(QPoint(0, height())));
}

void PlatinumLocationBar::pickUrl(const QString &url)
{
    hideCompletions();
    m_inlineTargetUrl.clear();
    m_inlineCompletedText.clear();
    m_edit->setText(url);
    emit urlSubmitted(url);
}

ToolbarGrip::ToolbarGrip(const QString &tooltip, QWidget *parent)
    : QWidget(parent)
{
    setFixedWidth(14);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tooltip);
}

void ToolbarGrip::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    update();
}

void ToolbarGrip::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        emit toggled();
    QWidget::mousePressEvent(event);
}

void ToolbarGrip::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    const PlatinumColors c = platinumColors(palette());
    const QRect box = rect().adjusted(2, 2, -2, -2);

    p.fillRect(box, c.button);
    p.setPen(c.light);
    p.drawLine(box.left(), box.top(), box.right(), box.top());
    p.drawLine(box.left(), box.top(), box.left(), box.bottom());
    p.setPen(c.dark);
    p.drawLine(box.right(), box.top(), box.right(), box.bottom());
    p.drawLine(box.left(), box.bottom(), box.right(), box.bottom());

    const int cx = box.center().x();
    const int ty = box.top() + 5;
    p.setBrush(c.text);
    p.setPen(Qt::NoPen);
    if (m_collapsed) {
        p.drawPolygon(QPolygon({QPoint(cx - 2, ty - 2), QPoint(cx + 2, ty + 1), QPoint(cx - 2, ty + 4)}));
    } else {
        p.drawPolygon(QPolygon({QPoint(cx - 3, ty), QPoint(cx + 3, ty), QPoint(cx, ty + 4)}));
    }

    int y = ty + 8;
    while (y < box.bottom() - 3) {
        p.setPen(c.light);
        p.drawPoint(cx - 1, y);
        p.setPen(c.dark);
        p.drawPoint(cx, y + 1);
        y += 3;
    }
}

CollapsedToolbarStrip::CollapsedToolbarStrip(const QString &title, QWidget *parent)
    : QWidget(parent)
    , m_title(title)
{
    setFixedHeight(14);
    setCursor(Qt::PointingHandCursor);
    setToolTip(ztr("Expand %1").arg(title));
    setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 9));
}

void CollapsedToolbarStrip::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        emit clicked();
    QWidget::mousePressEvent(event);
}

void CollapsedToolbarStrip::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    const PlatinumColors c = platinumColors(palette());
    p.fillRect(rect(), c.window);
    p.setBrush(c.text);
    p.setPen(Qt::NoPen);
    const int cy = height() / 2;
    p.drawPolygon(QPolygon({QPoint(6, cy - 3), QPoint(10, cy), QPoint(6, cy + 3)}));
    p.setFont(font());
    p.setPen(c.text);
    p.drawText(QRect(15, 0, width() - 18, height()), Qt::AlignVCenter | Qt::AlignLeft, m_title);
}

CollapsibleToolbar::CollapsibleToolbar(const QString &title, QWidget *body, QWidget *parent)
    : QWidget(parent)
    , m_title(title)
    , m_body(body)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_expandedRow = new QWidget(this);
    auto *rowLay = new QHBoxLayout(m_expandedRow);
    rowLay->setContentsMargins(2, 2, 4, 2);
    rowLay->setSpacing(4);
    m_grip = new ToolbarGrip(ztr("Collapse %1").arg(title), m_expandedRow);
    connect(m_grip, &ToolbarGrip::toggled, this, &CollapsibleToolbar::toggleCollapsed);
    rowLay->addWidget(m_grip);
    m_body->setParent(m_expandedRow);
    rowLay->addWidget(m_body, 1);

    m_collapsedBar = new CollapsedToolbarStrip(title, this);
    connect(m_collapsedBar, &CollapsedToolbarStrip::clicked, this, &CollapsibleToolbar::toggleCollapsed);
    m_collapsedBar->hide();

    outer->addWidget(m_expandedRow);
    outer->addWidget(m_collapsedBar);
}

void CollapsibleToolbar::toggleCollapsed()
{
    setCollapsed(!m_collapsed);
}

void CollapsibleToolbar::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    m_grip->setCollapsed(collapsed);
    m_expandedRow->setVisible(!collapsed);
    m_collapsedBar->setVisible(collapsed);
}

void CollapsibleToolbar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    const PlatinumColors c = platinumColors(palette());
    p.fillRect(rect(), c.window);
    p.setPen(c.light);
    p.drawLine(0, 0, width() - 1, 0);
    p.setPen(c.dark);
    p.drawLine(0, height() - 1, width() - 1, height() - 1);
}

PlatinumViewportFrame::PlatinumViewportFrame(QWidget *child, QWidget *parent)
    : QFrame(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2);
    lay->setSpacing(0);
    child->setParent(this);
    lay->addWidget(child);
}

void PlatinumViewportFrame::setBorderless(bool borderless)
{
    if (m_borderless == borderless)
        return;
    m_borderless = borderless;
    if (QLayout *lay = layout()) {
        const int m = m_borderless ? 0 : 2;
        lay->setContentsMargins(m, m, m, m);
    }
    update();
}

void PlatinumViewportFrame::paintEvent(QPaintEvent * /*event*/)
{
    if (m_borderless)
        return;

    QPainter p(this);
    const PlatinumColors c = platinumColors(palette());
    const int w = width();
    const int h = height();
    p.fillRect(rect(), c.window);
    p.setPen(c.dark);
    p.drawLine(0, 0, w - 1, 0);
    p.drawLine(0, 0, 0, h - 1);
    p.setPen(c.light);
    p.drawLine(0, h - 1, w - 1, h - 1);
    p.drawLine(w - 1, 0, w - 1, h - 1);
    p.setPen(c.shadow);
    p.drawRect(1, 1, w - 3, h - 3);
}

SlideChromeContainer::SlideChromeContainer(Edge edge, QWidget *parent)
    : QWidget(parent)
    , m_edge(edge)
{
    if (isHorizontal())
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    else
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_content = new QWidget(this);
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(0, 0, 0, 0);
    m_contentLayout->setSpacing(0);
    m_content->installEventFilter(this);

    m_anim = new QPropertyAnimation(this, "revealProgress", this);
    connect(m_anim, &QPropertyAnimation::finished, this, [this]() {
        m_animating = false;
        if (m_targetVisible) {
            m_progress = 1.0;
            if (isHorizontal()) {
                setMinimumWidth(0);
                setMaximumWidth(QWIDGETSIZE_MAX);
            } else {
                setMinimumHeight(0);
                setMaximumHeight(QWIDGETSIZE_MAX);
            }
            updateGeometry();
            updateContentGeometry();
        } else {
            m_progress = 0.0;
            if (isHorizontal())
                setFixedWidth(0);
            else
                setFixedHeight(0);
            hide();
        }
    });
}

void SlideChromeContainer::addWidget(QWidget *widget)
{
    if (!widget || !m_contentLayout)
        return;
    widget->setParent(m_content);
    m_contentLayout->addWidget(widget);
    updateGeometry();
    updateContentGeometry();
}

void SlideChromeContainer::removeWidget(QWidget *widget)
{
    if (!widget || !m_contentLayout || m_contentLayout->indexOf(widget) < 0)
        return;
    m_contentLayout->removeWidget(widget);
    updateGeometry();
    updateContentGeometry();
}

int SlideChromeContainer::naturalContentExtent() const
{
    if (!m_contentLayout)
        return 0;
    bool hasShownChild = false;
    for (int i = 0; i < m_contentLayout->count(); ++i) {
        if (QWidget *w = m_contentLayout->itemAt(i)->widget()) {
            if (!w->isHidden()) {
                hasShownChild = true;
                break;
            }
        }
    }
    if (!hasShownChild)
        return 0;
    m_contentLayout->activate();
    const QSize sh = m_contentLayout->sizeHint().expandedTo(m_contentLayout->minimumSize());
    return qMax(0, isHorizontal() ? sh.width() : sh.height());
}

void SlideChromeContainer::updateContentGeometry()
{
    if (!m_content)
        return;
    if (isHorizontal()) {
        const int h = height();
        const int naturalW = m_animating ? m_capturedExtent : naturalContentExtent();
        if (naturalW <= 0) {
            m_content->setGeometry(0, 0, 0, h);
            return;
        }
        if (m_edge == Edge::Left) {
            // Slide left off the left edge as container width shrinks toward 0.
            m_content->setGeometry(width() - naturalW, 0, naturalW, h);
        } else {
            // Slide right off the right edge as container width shrinks toward 0.
            m_content->setGeometry(0, 0, naturalW, h);
        }
        return;
    }

    const int w = width();
    const int naturalH = m_animating ? m_capturedExtent : naturalContentExtent();
    if (naturalH <= 0) {
        m_content->setGeometry(0, 0, w, 0);
        return;
    }
    if (m_edge == Edge::Top) {
        // Slide up off the top edge as container height shrinks toward 0.
        m_content->setGeometry(0, height() - naturalH, w, naturalH);
    } else {
        // Slide down off the bottom edge as container height shrinks toward 0.
        m_content->setGeometry(0, 0, w, naturalH);
    }
}

void SlideChromeContainer::slideTo(bool visible, int durationMs)
{
    if (m_anim->state() == QAbstractAnimation::Running && m_targetVisible == visible)
        return;
    if (!m_animating
        && ((visible && m_progress >= 0.999 && isVisible())
            || (!visible && m_progress <= 0.001 && !isVisible()))) {
        return;
    }

    m_anim->stop();
    m_targetVisible = visible;
    m_capturedExtent = naturalContentExtent();
    if (m_capturedExtent <= 0) {
        resetImmediate(visible);
        return;
    }

    if (visible && !isVisible()) {
        m_progress = 0.0;
        if (isHorizontal())
            setFixedWidth(0);
        else
            setFixedHeight(0);
        show();
    }

    m_animating = true;
    m_anim->setDuration(qMax(1, durationMs));
    m_anim->setEasingCurve(visible ? QEasingCurve::OutCubic : QEasingCurve::InOutCubic);
    m_anim->setStartValue(m_progress);
    m_anim->setEndValue(visible ? 1.0 : 0.0);
    m_anim->start();
}

void SlideChromeContainer::resetImmediate(bool visible)
{
    if (m_anim)
        m_anim->stop();
    m_animating = false;
    m_targetVisible = visible;
    m_progress = visible ? 1.0 : 0.0;
    if (visible) {
        if (isHorizontal()) {
            setMinimumWidth(0);
            setMaximumWidth(QWIDGETSIZE_MAX);
        } else {
            setMinimumHeight(0);
            setMaximumHeight(QWIDGETSIZE_MAX);
        }
        setVisible(true);
    } else {
        if (isHorizontal())
            setFixedWidth(0);
        else
            setFixedHeight(0);
        setVisible(false);
    }
    updateGeometry();
    updateContentGeometry();
}

bool SlideChromeContainer::isHiddenOrHiding() const
{
    if (m_animating)
        return !m_targetVisible;
    return !isVisible() || m_progress <= 0.001;
}

void SlideChromeContainer::setRevealProgress(qreal progress)
{
    m_progress = qBound<qreal>(0.0, progress, 1.0);
    const int baseExtent = m_animating ? m_capturedExtent : naturalContentExtent();
    const int targetExtent = qMax(0, qRound(baseExtent * m_progress));
    if (isHorizontal())
        setFixedWidth(targetExtent);
    else
        setFixedHeight(targetExtent);
    updateContentGeometry();
}

QSize SlideChromeContainer::sizeHint() const
{
    if (isHorizontal()) {
        const int w = m_animating
            ? qRound(m_capturedExtent * m_progress)
            : qRound(naturalContentExtent() * m_progress);
        const int h = m_content ? m_content->sizeHint().height() : 0;
        return QSize(qMax(0, w), qMax(0, h));
    }
    const int w = m_content ? m_content->sizeHint().width() : 0;
    const int h = m_animating
        ? qRound(m_capturedExtent * m_progress)
        : qRound(naturalContentExtent() * m_progress);
    return QSize(w, qMax(0, h));
}

QSize SlideChromeContainer::minimumSizeHint() const
{
    if (m_animating || m_progress < 0.999 || !isVisible())
        return QSize(0, 0);
    if (isHorizontal())
        return QSize(naturalContentExtent(), 0);
    return QSize(0, naturalContentExtent());
}

void SlideChromeContainer::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateContentGeometry();
}

bool SlideChromeContainer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_content && event->type() == QEvent::LayoutRequest) {
        if (!m_animating && m_progress >= 0.999) {
            updateGeometry();
            updateContentGeometry();
        }
    }
    return QWidget::eventFilter(watched, event);
}

PlatinumProgressBar::PlatinumProgressBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(116, 14);
    m_indeterminateTimer.setInterval(60);
    connect(&m_indeterminateTimer, &QTimer::timeout, this, &PlatinumProgressBar::advanceStripe);
}

void PlatinumProgressBar::setRange(int minimum, int maximum)
{
    m_min = minimum;
    m_max = qMax(minimum, maximum);
    setValue(m_value);
}

void PlatinumProgressBar::setValue(int value)
{
    const int clamped = qBound(m_min, value, m_max);
    if (clamped != m_value) {
        m_value = clamped;
        update();
    }
}

void PlatinumProgressBar::setIndeterminate(bool indeterminate)
{
    if (m_indeterminate == indeterminate)
        return;
    m_indeterminate = indeterminate;
    if (m_indeterminate) {
        m_indeterminateTimer.start();
    } else {
        m_indeterminateTimer.stop();
        m_stripeOffset = 0;
    }
    update();
}

void PlatinumProgressBar::advanceStripe()
{
    m_stripeOffset = (m_stripeOffset + 1) % 12;
    update();
}

void PlatinumProgressBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const PlatinumColors c = platinumColors(palette());
    const bool isDark = c.button.lightness() < 128;
    const int w = width();
    const int h = height();
    if (w < 8 || h < 8)
        return;

    // Outer 1px sunken Platinum frame (matches pl_progress_paint)
    p.fillRect(rect(), c.window);
    p.setPen(isDark ? QColor(QStringLiteral("#444444")) : QColor(QStringLiteral("#bbbbbb")));
    p.drawLine(0, 0, w - 2, 0);
    p.drawLine(0, 0, 0, h - 2);
    p.setPen(isDark ? QColor(QStringLiteral("#555555")) : QColor(QStringLiteral("#ffffff")));
    p.drawLine(1, h - 1, w - 1, h - 1);
    p.drawLine(w - 1, 1, w - 1, h - 1);

    // Inner 1px crisp black box
    p.setPen(QColor(QStringLiteral("#000000")));
    p.drawRect(1, 1, w - 3, h - 3);

    const QRect inner(2, 2, w - 4, h - 4);
    const int innerW = inner.width();
    const int innerH = inner.height();
    if (innerW <= 0 || innerH <= 0)
        return;

    // Empty Platinum trough
    const QColor troughBg = isDark ? QColor(QStringLiteral("#2c2c2c")) : QColor(QStringLiteral("#cccccc"));
    const QColor troughHi = isDark ? QColor(QStringLiteral("#3a3a3a")) : QColor(QStringLiteral("#dddddd"));
    const QColor troughLo = isDark ? QColor(QStringLiteral("#1e1e1e")) : QColor(QStringLiteral("#999999"));
    p.fillRect(inner, troughBg);
    p.setPen(troughLo);
    p.drawLine(inner.left(), inner.top(), inner.right(), inner.top());
    p.drawLine(inner.left(), inner.top(), inner.left(), inner.bottom());
    p.setPen(troughHi);
    p.drawLine(inner.left(), inner.bottom(), inner.right(), inner.bottom());
    p.drawLine(inner.right(), inner.top(), inner.right(), inner.bottom());

    // 10-row cylindrical 3D accent ramp derived from palette Highlight
    QColor baseAccent = c.highlight;
    if (!baseAccent.isValid())
        baseAccent = QColor(QStringLiteral("#9999cc"));
    const bool neutral = baseAccent.saturation() < 12;
    const QColor specular = isDark ? baseAccent.lighter(150) : QColor(QStringLiteral("#eeeeee"));

    auto blend = [](const QColor &a, const QColor &b, double t) {
        return QColor(
            int(a.red() + (b.red() - a.red()) * t),
            int(a.green() + (b.green() - a.green()) * t),
            int(a.blue() + (b.blue() - a.blue()) * t));
    };

    QColor ramp[10];
    const QColor midCol = neutral ? QColor(QStringLiteral("#888888")) : baseAccent;
    const QColor darkCol = midCol.darker(155);
    const QColor darkMid = midCol.darker(122);
    const QColor lightCol = midCol.lighter(118);
    const QColor brightCol = blend(midCol, specular, 0.65);

    ramp[0] = darkMid;
    ramp[1] = midCol;
    ramp[2] = lightCol;
    ramp[3] = brightCol;
    ramp[4] = specular;
    ramp[5] = brightCol;
    ramp[6] = lightCol;
    ramp[7] = midCol;
    ramp[8] = darkMid;
    ramp[9] = darkCol;

    if (m_indeterminate) {
        p.save();
        p.setClipRect(inner);
        for (int y = 0; y < innerH; ++y) {
            const QColor stripeLight = specular;
            const QColor stripeDark = ramp[y < 10 ? y : 9];
            for (int x = 0; x < innerW; ++x) {
                const int phase = (x + y + m_stripeOffset) % 12;
                p.setPen(phase < 6 ? stripeDark : stripeLight);
                p.drawPoint(inner.left() + x, inner.top() + y);
            }
        }
        p.restore();
        return;
    }

    const int span = m_max - m_min;
    const int fillW = (span > 0) ? qRound((double(m_value - m_min) / double(span)) * innerW) : 0;
    if (fillW <= 0)
        return;

    const int clampedFill = qMin(fillW, innerW);
    for (int row = 0; row < innerH; ++row) {
        const int rIdx = qBound(0, (row * 10) / qMax(1, innerH), 9);
        p.setPen(ramp[rIdx]);
        p.drawLine(inner.left(), inner.top() + row, inner.left() + clampedFill - 1, inner.top() + row);
    }

    if (clampedFill >= 2) {
        p.setPen(darkCol);
        p.drawLine(
            inner.left() + clampedFill - 1, inner.top(),
            inner.left() + clampedFill - 1, inner.bottom());
    }

    if (clampedFill < innerW) {
        const int sepX = inner.left() + clampedFill;
        p.setPen(QColor(QStringLiteral("#000000")));
        p.drawLine(sepX, inner.top(), sepX, inner.bottom());
        if (sepX + 1 <= inner.right()) {
            p.setPen(isDark ? QColor(QStringLiteral("#141414")) : QColor(QStringLiteral("#666666")));
            p.drawLine(sepX + 1, inner.top(), sepX + 1, inner.bottom());
        }
        if (sepX + 2 <= inner.right()) {
            p.setPen(isDark ? QColor(QStringLiteral("#202020")) : QColor(QStringLiteral("#999999")));
            p.drawLine(sepX + 2, inner.top(), sepX + 2, inner.bottom());
        }
    }
}

ElidingStatusLabel::ElidingStatusLabel(const QString &text, QWidget *parent)
    : QLabel(parent)
    , m_fullText(text)
{
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setMinimumWidth(0);
}

void ElidingStatusLabel::setStatusText(const QString &text)
{
    if (m_fullText == text)
        return;
    m_fullText = text;
    const QString elided = fontMetrics().elidedText(m_fullText, Qt::ElideMiddle, qMax(1, width()));
    setToolTip(elided != m_fullText ? m_fullText : QString());
    update();
}

QSize ElidingStatusLabel::minimumSizeHint() const
{
    return QSize(0, QLabel::minimumSizeHint().height());
}

QSize ElidingStatusLabel::sizeHint() const
{
    return QSize(0, QLabel::sizeHint().height());
}

void ElidingStatusLabel::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setFont(font());
    p.setPen(palette().color(QPalette::WindowText));
    const QString elided = fontMetrics().elidedText(m_fullText, Qt::ElideMiddle, qMax(1, width()));
    p.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft, elided);
}

namespace {

struct ActiveTabDragSession {
    QPointer<PlatinumTabBar> sourceBar;
    int sourceIndex = -1;
    QPointer<PlatinumTabBar> targetBar;
    int targetInsertIndex = -1;
    bool dropped = false;
    bool cancelled = false;
};

ActiveTabDragSession g_activeTabDrag;

class TabDragCancelFilter : public QObject {
public:
    explicit TabDragCancelFilter(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

protected:
    bool eventFilter(QObject * /*watched*/, QEvent *event) override
    {
        if (event && event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape)
                g_activeTabDrag.cancelled = true;
        }
        return false;
    }
};

bool hasOtherVisibleTabBar(const PlatinumTabBar *self)
{
    if (!self)
        return false;
    QWidget *ownWin = self->window();
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (!top || top == ownWin || !top->isVisible())
            continue;
        for (PlatinumTabBar *bar : top->findChildren<PlatinumTabBar *>()) {
            if (bar && bar != self && bar->isVisible())
                return true;
        }
    }
    return false;
}

}  // namespace

PlatinumTabBar::PlatinumTabBar(QWidget *parent)
    : QWidget(parent)
    , m_pageIcon(makeMiniIcon(QStringLiteral("page"), 12))
{
    setMouseTracking(true);
    setAcceptDrops(true);
    setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 11));
    updateGeometryConstraints();
}

void PlatinumTabBar::setTabStyle(TabStyle style)
{
    if (m_style == style)
        return;
    m_style = style;
    updateGeometryConstraints();
    updateGeometry();
    update();
}

void PlatinumTabBar::setCollapsed(bool collapsed)
{
    if (m_collapsed == collapsed)
        return;
    m_collapsed = collapsed;
    m_hoveredTab = -1;
    m_hoveredClose = -1;
    m_hoveredNewTab = false;
    m_hoveredCollapse = false;
    updateGeometryConstraints();
    updateGeometry();
    update();
    emit collapsedChanged(m_collapsed);
}

void PlatinumTabBar::updateGeometryConstraints()
{
    if (m_style == TabStyle::IE45Left) {
        const int w = m_collapsed ? 38 : 142;
        setMinimumSize(w, 0);
        setMaximumSize(w, QWIDGETSIZE_MAX);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    } else {
        setMinimumSize(0, 26);
        setMaximumSize(QWIDGETSIZE_MAX, 26);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
}

int PlatinumTabBar::addTab(const QString &title)
{
    return insertTab(int(m_tabs.size()), title);
}

int PlatinumTabBar::insertTab(int index, const QString &title)
{
    const int idx = qBound(0, index, int(m_tabs.size()));
    m_tabs.insert(idx, TabItem{title.isEmpty() ? ztr("Untitled") : title, QString(), false, QIcon()});
    if (m_currentIndex < 0)
        m_currentIndex = idx;
    else if (m_currentIndex >= idx)
        ++m_currentIndex;
    m_hoveredTab = -1;
    m_hoveredClose = -1;
    update();
    return idx;
}

void PlatinumTabBar::removeTab(int index)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    m_tabs.removeAt(index);
    if (m_tabs.isEmpty()) {
        m_currentIndex = -1;
    } else if (m_currentIndex >= m_tabs.size()) {
        m_currentIndex = int(m_tabs.size()) - 1;
    } else if (m_currentIndex > index) {
        --m_currentIndex;
    }
    m_hoveredTab = -1;
    m_hoveredClose = -1;
    update();
}

void PlatinumTabBar::moveTab(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_tabs.size() || to >= m_tabs.size())
        return;
    m_tabs.move(from, to);
    if (m_currentIndex == from) {
        m_currentIndex = to;
    } else if (from < m_currentIndex && to >= m_currentIndex) {
        --m_currentIndex;
    } else if (from > m_currentIndex && to <= m_currentIndex) {
        ++m_currentIndex;
    }
    m_hoveredTab = -1;
    m_hoveredClose = -1;
    update();
}

void PlatinumTabBar::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_tabs.size() || index == m_currentIndex)
        return;
    m_currentIndex = index;
    update();
}

void PlatinumTabBar::setTabTitle(int index, const QString &title)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    const QString resolved = title.isEmpty() ? ztr("Untitled") : title;
    if (m_tabs[index].title != resolved) {
        m_tabs[index].title = resolved;
        update();
    }
}

void PlatinumTabBar::setTabUrl(int index, const QString &url)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    m_tabs[index].url = url;
}

void PlatinumTabBar::setTabLoading(int index, bool loading)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    if (m_tabs[index].loading != loading) {
        m_tabs[index].loading = loading;
        update();
    }
}

void PlatinumTabBar::setTabIcon(int index, const QIcon &icon)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    m_tabs[index].icon = icon;
    update();
}

QVector<PlatinumTabBar::TabGeometry> PlatinumTabBar::computeTabGeometries(
    QRect *outNewTabRect,
    QRect *outToggleRect) const
{
    QVector<TabGeometry> geoms;
    const int n = int(m_tabs.size());
    geoms.reserve(n);
    if (outToggleRect)
        *outToggleRect = QRect();

    if (m_style == TabStyle::IE45Left) {
        if (outToggleRect) {
            *outToggleRect = m_collapsed
                ? QRect(6, 4, qMax(20, width() - 12), 20)
                : QRect(width() - 25, 4, 20, 20);
        }
        const int tabH = m_collapsed ? 28 : 26;
        const int newBtnH = 22;
        int y = 28;
        for (int i = 0; i < n; ++i) {
            if (y + tabH + newBtnH + 8 > height())
                break;
            QRect tr(4, y, width() - 4, tabH);
            QRect cr = m_collapsed
                ? QRect()
                : QRect(tr.right() - 16, tr.center().y() - 6, 12, 12);
            geoms.append({tr, cr});
            y += tabH + 2;
        }
        if (outNewTabRect)
            *outNewTabRect = QRect(6, qMin(y + 2, qMax(28, height() - newBtnH - 4)), width() - 12, newBtnH);
    } else {
        const int newBtnW = 22;
        const int avail = qMax(40, width() - newBtnW - 12);
        const int tabW = n > 0 ? qBound(64, avail / n, 175) : 120;
        int x = 4;
        for (int i = 0; i < n; ++i) {
            QRect tr(x, 3, tabW, height() - 3);
            QRect cr(tr.right() - 17, tr.center().y() - 5, 12, 12);
            geoms.append({tr, cr});
            x += tabW + 2;
        }
        if (outNewTabRect)
            *outNewTabRect = QRect(x + 2, 5, newBtnW, height() - 8);
    }
    return geoms;
}

int PlatinumTabBar::insertionIndexAt(const QVector<TabGeometry> &geoms, const QPoint &pos) const
{
    for (int i = 0; i < geoms.size(); ++i) {
        const QRect &r = geoms[i].tabRect;
        if (m_style == TabStyle::IE45Left) {
            if (pos.y() < r.center().y())
                return i;
        } else if (pos.x() < r.center().x()) {
            return i;
        }
    }
    return int(geoms.size());
}

void PlatinumTabBar::mousePressEvent(QMouseEvent *event)
{
    QRect newTabRect;
    QRect toggleRect;
    const QVector<TabGeometry> geoms = computeTabGeometries(&newTabRect, &toggleRect);
    const QPoint pos = event->pos();

    m_pressTab = -1;
    m_dragging = false;
    m_dropIndex = -1;

    if (event->button() == Qt::LeftButton && m_style == TabStyle::IE45Left && toggleRect.contains(pos)) {
        setCollapsed(!m_collapsed);
        return;
    }

    if (event->button() == Qt::LeftButton && newTabRect.contains(pos)) {
        emit newTabRequested();
        return;
    }

    for (int i = 0; i < geoms.size(); ++i) {
        if (geoms[i].tabRect.contains(pos)) {
            if (event->button() == Qt::MiddleButton
                || (event->button() == Qt::LeftButton
                    && m_tabs.size() > 1
                    && geoms[i].closeRect.isValid()
                    && geoms[i].closeRect.contains(pos))) {
                emit tabCloseRequested(i);
                return;
            }
            if (event->button() == Qt::LeftButton) {
                m_pressTab = i;
                m_pressPos = pos;
                if (i != m_currentIndex) {
                    m_currentIndex = i;
                    update();
                    emit currentChanged(i);
                }
                return;
            }
        }
    }
    QWidget::mousePressEvent(event);
}

void PlatinumTabBar::contextMenuEvent(QContextMenuEvent *event)
{
    const QVector<TabGeometry> geoms = computeTabGeometries(nullptr, nullptr);
    const QPoint pos = event->pos();
    for (int i = 0; i < geoms.size(); ++i) {
        if (geoms[i].tabRect.contains(pos)) {
            emit tabContextMenuRequested(i, event->globalPos());
            event->accept();
            return;
        }
    }
    QWidget::contextMenuEvent(event);
}

PlatinumTabBar *PlatinumTabBar::activeDragSource()
{
    return g_activeTabDrag.sourceBar.data();
}

bool PlatinumTabBar::isTabDragMime(const QMimeData *mime)
{
    if (!mime || !g_activeTabDrag.sourceBar)
        return false;
    const QString format = QString::fromLatin1(kTabMimeType);
    return mime->hasFormat(format)
        && mime->data(format) == QByteArray::number(QCoreApplication::applicationPid());
}

int PlatinumTabBar::dropIndexForPos(const QPoint &pos) const
{
    return insertionIndexAt(computeTabGeometries(nullptr), pos);
}

void PlatinumTabBar::setExternalDropIndex(int index)
{
    if (m_externalDropIndex == index)
        return;
    m_externalDropIndex = index;
    update();
}

void PlatinumTabBar::clearExternalDropIndex()
{
    if (m_externalDropIndex < 0)
        return;
    m_externalDropIndex = -1;
    update();
}

bool PlatinumTabBar::acceptExternalDrop(const QPoint &pos)
{
    clearExternalDropIndex();
    if (!g_activeTabDrag.sourceBar || g_activeTabDrag.sourceIndex < 0)
        return false;
    g_activeTabDrag.targetBar = this;
    g_activeTabDrag.targetInsertIndex = dropIndexForPos(pos);
    g_activeTabDrag.dropped = true;
    return true;
}

void PlatinumTabBar::startTabDrag(int from)
{
    if (from < 0 || from >= m_tabs.size())
        return;

    const QVector<TabGeometry> geoms = computeTabGeometries(nullptr);
    QPixmap dragPixmap;
    QPoint dragHotspot(16, 12);
    if (from < geoms.size() && !geoms[from].tabRect.isEmpty()) {
        const QRect tabRect = geoms[from].tabRect;
        const bool wasDragging = m_dragging;
        m_dragging = false;
        dragPixmap = grab(tabRect);
        m_dragging = wasDragging;
        const QPoint localHot = m_pressPos - tabRect.topLeft();
        dragHotspot = QPoint(
            qBound(0, localHot.x(), qMax(0, tabRect.width() - 1)),
            qBound(0, localHot.y(), qMax(0, tabRect.height() - 1)));
    }

    m_dragging = true;
    m_dropIndex = -1;
    update();

    g_activeTabDrag = ActiveTabDragSession{};
    g_activeTabDrag.sourceBar = this;
    g_activeTabDrag.sourceIndex = from;

    auto *mimeData = new QMimeData();
    mimeData->setData(
        QString::fromLatin1(kTabMimeType),
        QByteArray::number(QCoreApplication::applicationPid()));

    auto *drag = new QDrag(this);
    drag->setMimeData(mimeData);
    if (!dragPixmap.isNull()) {
        drag->setPixmap(dragPixmap);
        drag->setHotSpot(dragHotspot);
    }

    TabDragCancelFilter cancelFilter;
    qApp->installEventFilter(&cancelFilter);
    unsetCursor();

    const QPointer<PlatinumTabBar> self(this);
    drag->exec(Qt::MoveAction);
    qApp->removeEventFilter(&cancelFilter);

    const ActiveTabDragSession result = g_activeTabDrag;
    g_activeTabDrag = ActiveTabDragSession{};

    if (!self)
        return;

    m_pressTab = -1;
    m_dragging = false;
    m_dropIndex = -1;
    m_externalDropIndex = -1;
    unsetCursor();
    update();

    if (result.cancelled || from < 0 || from >= m_tabs.size())
        return;

    if (result.dropped && result.targetBar) {
        if (result.targetBar == this) {
            int to = result.targetInsertIndex;
            if (to > from)
                --to;
            to = qBound(0, to, int(m_tabs.size()) - 1);
            if (to != from)
                emit tabMoveRequested(from, to);
        } else {
            emit tabTransferRequested(from, result.targetBar.data(), result.targetInsertIndex);
        }
        return;
    }

    if (m_tabs.size() > 1)
        emit tabDetachRequested(from, QCursor::pos());
}

void PlatinumTabBar::mouseMoveEvent(QMouseEvent *event)
{
    QRect newTabRect;
    QRect toggleRect;
    const QVector<TabGeometry> geoms = computeTabGeometries(&newTabRect, &toggleRect);
    const QPoint pos = event->pos();

    if (m_pressTab >= 0 && (event->buttons() & Qt::LeftButton)) {
        const bool canReorder = (m_tabs.size() > 1);
        const bool canDragOut = (m_tabs.size() > 1) || hasOtherVisibleTabBar(this);
        if (!canReorder && !canDragOut)
            return;

        if (!m_dragging
            && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            m_hoveredTab = -1;
            m_hoveredClose = -1;
            m_hoveredNewTab = false;
            m_hoveredCollapse = false;
            setToolTip(QString());
            setCursor(Qt::ClosedHandCursor);
        }
        if (m_dragging) {
            if (!canReorder) {
                startTabDrag(m_pressTab);
                return;
            }

            const QRect reorderBounds = (m_style == TabStyle::ChromeTop)
                ? QRect(-16, -24, qMin(width() + 32, newTabRect.right() + 64), height() + 48)
                : QRect(-24, -16, width() + 48, qMin(height() + 32, newTabRect.bottom() + 64));
            if (canDragOut && !reorderBounds.contains(pos)) {
                startTabDrag(m_pressTab);
                return;
            }

            const int drop = insertionIndexAt(geoms, pos);
            if (drop != m_dropIndex) {
                m_dropIndex = drop;
                update();
            }
            return;
        }
    }

    int hovTab = -1;
    int hovClose = -1;
    for (int i = 0; i < geoms.size(); ++i) {
        if (geoms[i].tabRect.contains(pos)) {
            hovTab = i;
            if (m_tabs.size() > 1 && geoms[i].closeRect.isValid() && geoms[i].closeRect.contains(pos))
                hovClose = i;
            break;
        }
    }
    const bool hovNew = newTabRect.contains(pos);
    const bool hovCollapse = (m_style == TabStyle::IE45Left) && toggleRect.contains(pos);

    if (hovTab != m_hoveredTab
        || hovClose != m_hoveredClose
        || hovNew != m_hoveredNewTab
        || hovCollapse != m_hoveredCollapse) {
        m_hoveredTab = hovTab;
        m_hoveredClose = hovClose;
        m_hoveredNewTab = hovNew;
        m_hoveredCollapse = hovCollapse;
        if (hovCollapse) {
            setToolTip(m_collapsed ? ztr("Expand Tabs Sidebar") : ztr("Collapse Tabs Sidebar"));
        } else if (hovTab >= 0 && hovTab < m_tabs.size()) {
            const TabItem &t = m_tabs[hovTab];
            setToolTip(t.url.isEmpty() ? t.title : QStringLiteral("%1\n%2").arg(t.title, t.url));
        } else if (hovNew) {
            setToolTip(ztr("New Tab (Ctrl+T)"));
        } else {
            setToolTip(QString());
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void PlatinumTabBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging && m_pressTab >= 0) {
        const int from = m_pressTab;
        const int drop = m_dropIndex;
        const QPoint pos = event->pos();
        const bool insideBar = rect().contains(pos);

        m_pressTab = -1;
        m_dragging = false;
        m_dropIndex = -1;
        unsetCursor();
        update();

        if (insideBar && drop >= 0 && m_tabs.size() > 1) {
            int to = drop;
            if (to > from)
                --to;
            to = qBound(0, to, int(m_tabs.size()) - 1);
            if (to != from)
                emit tabMoveRequested(from, to);
        }
        return;
    }

    m_pressTab = -1;
    m_dragging = false;
    m_dropIndex = -1;
    unsetCursor();
    QWidget::mouseReleaseEvent(event);
}

void PlatinumTabBar::dragEnterEvent(QDragEnterEvent *event)
{
    if (!isTabDragMime(event->mimeData())) {
        event->ignore();
        return;
    }
    setExternalDropIndex(dropIndexForPos(event->position().toPoint()));
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void PlatinumTabBar::dragMoveEvent(QDragMoveEvent *event)
{
    if (!isTabDragMime(event->mimeData())) {
        clearExternalDropIndex();
        event->ignore();
        return;
    }
    setExternalDropIndex(dropIndexForPos(event->position().toPoint()));
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void PlatinumTabBar::dragLeaveEvent(QDragLeaveEvent *event)
{
    clearExternalDropIndex();
    QWidget::dragLeaveEvent(event);
}

void PlatinumTabBar::dropEvent(QDropEvent *event)
{
    if (!isTabDragMime(event->mimeData())) {
        clearExternalDropIndex();
        event->ignore();
        return;
    }
    if (acceptExternalDrop(event->position().toPoint())) {
        event->setDropAction(Qt::MoveAction);
        event->accept();
    } else {
        event->ignore();
    }
}

void PlatinumTabBar::leaveEvent(QEvent *event)
{
    m_hoveredTab = -1;
    m_hoveredClose = -1;
    m_hoveredNewTab = false;
    m_hoveredCollapse = false;
    update();
    QWidget::leaveEvent(event);
}

void PlatinumTabBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const PlatinumColors c = platinumColors(palette());

    QRect newTabRect;
    QRect toggleRect;
    const QVector<TabGeometry> geoms = computeTabGeometries(&newTabRect, &toggleRect);

    auto drawTabIcon = [this, &p](const TabItem &item, const QRect &r) {
        QPixmap pm;
        if (!item.icon.isNull()) {
            pm = item.icon.pixmap(16, 16);
            if (!pm.isNull() && (pm.width() > 16 || pm.height() > 16))
                pm = pm.scaled(16, 16, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        if (pm.isNull())
            pm = m_pageIcon;
        if (!pm.isNull()) {
            const int x = (m_style == TabStyle::IE45Left && m_collapsed)
                ? r.left() + (r.width() - pm.width()) / 2
                : r.left() + 4 + (16 - pm.width()) / 2;
            const int y = r.center().y() - pm.height() / 2;
            p.drawPixmap(x, y, pm);
        }
    };

    if (m_style == TabStyle::IE45Left) {
        p.fillRect(rect(), c.midlight);
        // Right separator line connecting to viewport
        p.setPen(c.dark);
        p.drawLine(width() - 1, 0, width() - 1, height() - 1);

        // Header strip with optional "Tabs" label and collapse/expand bevel button
        if (!m_collapsed) {
            QFont hdrFont = font();
            hdrFont.setBold(true);
            p.setFont(hdrFont);
            p.setPen(c.text);
            p.drawText(
                QRect(8, 4, qMax(10, width() - 36), 20),
                Qt::AlignVCenter | Qt::AlignLeft,
                ztr("Tabs"));
        }
        if (toggleRect.isValid()) {
            drawPlatinumBevelButton(p, toggleRect, palette(), true, false, m_hoveredCollapse, this);
            const int cx = toggleRect.center().x();
            const int cy = toggleRect.center().y();
            p.setPen(c.text);
            auto drawChevron = [&p](int tipX, int midY, int dir) {
                // dir = -1 points left, +1 points right
                p.drawPoint(tipX, midY);
                p.drawPoint(tipX - dir, midY - 1);
                p.drawPoint(tipX - dir, midY + 1);
                p.drawPoint(tipX - dir * 2, midY - 2);
                p.drawPoint(tipX - dir * 2, midY + 2);
                p.drawPoint(tipX - dir * 3, midY - 3);
                p.drawPoint(tipX - dir * 3, midY + 3);
            };
            if (m_collapsed) {
                drawChevron(cx + 1, cy, +1);
                drawChevron(cx + 4, cy, +1);
            } else {
                drawChevron(cx - 4, cy, -1);
                drawChevron(cx, cy, -1);
            }
        }
        p.setPen(c.dark);
        p.drawLine(4, 25, width() - 5, 25);

        for (int i = 0; i < geoms.size(); ++i) {
            const QRect &r = geoms[i].tabRect;
            const QRect &cr = geoms[i].closeRect;
            const bool active = (i == m_currentIndex);
            const bool hovered = (i == m_hoveredTab);
            const bool dragging = m_dragging && (i == m_pressTab);

            p.fillRect(
                r,
                dragging ? c.mid
                         : (active ? c.highlight : (hovered ? c.midlight : c.button)));

            // Classic left-side folder tab bevel
            p.setPen(c.shadow);
            p.drawLine(r.left(), r.top() + 1, r.left(), r.bottom() - 1);
            p.drawLine(r.left() + 1, r.top(), r.right(), r.top());
            p.drawLine(r.left() + 1, r.bottom(), r.right(), r.bottom());

            p.setPen(active ? c.highlight.lighter(130) : c.midlight);
            p.drawLine(r.left() + 1, r.top() + 1, r.right() - (active ? 0 : 1), r.top() + 1);
            p.drawLine(r.left() + 1, r.top() + 1, r.left() + 1, r.bottom() - 1);

            if (!active) {
                p.setPen(c.dark);
                p.drawLine(r.right(), r.top() + 1, r.right(), r.bottom() - 1);
                p.drawLine(r.left() + 1, r.bottom() - 1, r.right(), r.bottom() - 1);
            } else {
                p.fillRect(r.right() - 1, r.top() + 1, 2, r.height() - 2, c.highlight);
            }

            drawTabIcon(m_tabs[i], r);

            if (!m_collapsed) {
                const QColor tabTextColor = active ? palette().color(QPalette::HighlightedText) : c.text;
                QFont f = font();
                f.setBold(active);
                p.setFont(f);
                p.setPen(tabTextColor);
                const int textLeft = r.left() + 23;
                const int textRight = (m_tabs.size() > 1) ? cr.left() - 3 : r.right() - 4;
                const QString elided = p.fontMetrics().elidedText(
                    m_tabs[i].title, Qt::ElideRight, qMax(10, textRight - textLeft));
                p.drawText(
                    QRect(textLeft, r.top(), qMax(10, textRight - textLeft), r.height()),
                    Qt::AlignVCenter | Qt::AlignLeft,
                    elided);

                if (m_tabs.size() > 1 && cr.isValid()) {
                    if (m_hoveredClose == i) {
                        p.fillRect(cr, c.mid);
                        p.setPen(c.dark);
                        p.drawRect(cr.adjusted(0, 0, -1, -1));
                        p.setPen(c.text);
                    } else {
                        p.setPen(tabTextColor);
                    }
                    p.drawLine(cr.left() + 3, cr.top() + 3, cr.right() - 3, cr.bottom() - 3);
                    p.drawLine(cr.right() - 3, cr.top() + 3, cr.left() + 3, cr.bottom() - 3);
                }
            }
        }

        const int indicatorIndex = (m_externalDropIndex >= 0)
            ? m_externalDropIndex
            : (m_dragging ? m_dropIndex : -1);
        if (indicatorIndex >= 0 && !geoms.isEmpty()) {
            const int y = (indicatorIndex < geoms.size())
                ? geoms[indicatorIndex].tabRect.top() - 1
                : geoms.last().tabRect.bottom() + 1;
            p.setPen(QPen(c.dark, 2));
            p.drawLine(4, y, width() - 6, y);
        }

        // "+ New Tab" Platinum bevel button ("+" only when collapsed)
        drawPlatinumBevelButton(p, newTabRect, palette(), true, false, m_hoveredNewTab, this);
        p.setFont(font());
        p.setPen(c.text);
        p.drawText(
            newTabRect,
            Qt::AlignCenter,
            m_collapsed ? QStringLiteral("+") : (QStringLiteral("+ ") + ztr("New Tab")));
    } else {
        p.fillRect(rect(), c.mid);
        p.setPen(c.dark);
        p.drawLine(0, height() - 1, width() - 1, height() - 1);

        for (int i = 0; i < geoms.size(); ++i) {
            const QRect &r = geoms[i].tabRect;
            const QRect &cr = geoms[i].closeRect;
            const bool active = (i == m_currentIndex);
            const bool hovered = (i == m_hoveredTab);
            const bool dragging = m_dragging && (i == m_pressTab);

            p.fillRect(
                r,
                dragging ? c.mid
                         : (active ? c.highlight : (hovered ? c.midlight : c.button)));

            p.setPen(c.shadow);
            p.drawLine(r.left(), r.top() + 1, r.left(), r.bottom());
            p.drawLine(r.left() + 1, r.top(), r.right() - 1, r.top());
            p.drawLine(r.right(), r.top() + 1, r.right(), r.bottom());

            p.setPen(active ? c.highlight.lighter(130) : c.midlight);
            p.drawLine(r.left() + 1, r.top() + 1, r.right() - 1, r.top() + 1);
            p.drawLine(r.left() + 1, r.top() + 1, r.left() + 1, r.bottom() - 1);

            p.setPen(active ? c.highlight.darker(130) : c.dark);
            p.drawLine(r.right() - 1, r.top() + 1, r.right() - 1, r.bottom() - 1);

            if (active) {
                p.fillRect(r.left() + 1, r.bottom(), r.width() - 2, 1, c.highlight);
            }

            drawTabIcon(m_tabs[i], r);

            const QColor tabTextColor = active ? palette().color(QPalette::HighlightedText) : c.text;
            QFont f = font();
            f.setBold(active);
            p.setFont(f);
            p.setPen(tabTextColor);
            const int textLeft = r.left() + 23;
            const int textRight = (m_tabs.size() > 1) ? cr.left() - 3 : r.right() - 4;
            const QString elided = p.fontMetrics().elidedText(
                m_tabs[i].title, Qt::ElideRight, qMax(10, textRight - textLeft));
            p.drawText(
                QRect(textLeft, r.top(), qMax(10, textRight - textLeft), r.height()),
                Qt::AlignVCenter | Qt::AlignLeft,
                elided);

            if (m_tabs.size() > 1) {
                if (m_hoveredClose == i) {
                    p.fillRect(cr, c.mid);
                    p.setPen(c.dark);
                    p.drawRect(cr.adjusted(0, 0, -1, -1));
                    p.setPen(c.text);
                } else {
                    p.setPen(tabTextColor);
                }
                p.drawLine(cr.left() + 3, cr.top() + 3, cr.right() - 3, cr.bottom() - 3);
                p.drawLine(cr.right() - 3, cr.top() + 3, cr.left() + 3, cr.bottom() - 3);
            }
        }

        const int indicatorIndex = (m_externalDropIndex >= 0)
            ? m_externalDropIndex
            : (m_dragging ? m_dropIndex : -1);
        if (indicatorIndex >= 0 && !geoms.isEmpty()) {
            const int x = (indicatorIndex < geoms.size())
                ? geoms[indicatorIndex].tabRect.left() - 1
                : geoms.last().tabRect.right() + 1;
            p.setPen(QPen(c.text, 2));
            p.drawLine(x, 2, x, height() - 2);
        }

        // "+" button
        drawPlatinumBevelButton(p, newTabRect, palette(), true, false, m_hoveredNewTab, this);
        p.setFont(font());
        p.setPen(c.text);
        p.drawText(newTabRect, Qt::AlignCenter, QStringLiteral("+"));
    }
}

static constexpr int kSplashWidth = 276;
static constexpr int kSplashHeight = 412;

NetzacSplashScreen::NetzacSplashScreen(QScreen *targetScreen, QWidget *parent)
    : QWidget(
          parent,
          Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
#if defined(Q_OS_LINUX)
              | Qt::BypassWindowManagerHint
#endif
          )
    , m_targetScreen(targetScreen)
    , m_waylandSplash(std::make_unique<WaylandLayerSplash>())
{
    resize(kSplashWidth, kSplashHeight);
    setFixedSize(kSplashWidth, kSplashHeight);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    centerOnScreen(m_targetScreen.data());
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &NetzacSplashScreen::advanceFrame);
}

NetzacSplashScreen::~NetzacSplashScreen()
{
    if (m_waylandSplash)
        m_waylandSplash->close();
}

void NetzacSplashScreen::showSplash()
{
    QScreen *scr = m_targetScreen.data();
    if (!scr)
        scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    m_targetScreen = scr;

    if (m_waylandSplash) {
        const int scale = qMax(1, qRound(scr ? scr->devicePixelRatio() : 1.0));
        const bool ok = m_waylandSplash->show(
            kSplashWidth,
            kSplashHeight,
            scale,
            [this](QPainter &p, int w, int h) { paintSplash(p, w, h); });
        if (ok) {
            if (!m_timer.isActive())
                m_timer.start();
            return;
        }
    }

    show();
    centerOnScreen(m_targetScreen.data());
}

void NetzacSplashScreen::hideSplash()
{
    m_timer.stop();
    if (m_waylandSplash && m_waylandSplash->isActive())
        m_waylandSplash->close();
    if (isVisible())
        hide();
}

void NetzacSplashScreen::closeSplash()
{
    m_timer.stop();
    if (m_waylandSplash && m_waylandSplash->isActive())
        m_waylandSplash->close();
    if (isVisible())
        close();
}

void NetzacSplashScreen::centerOnScreen(QScreen *targetScreen)
{
    if (m_waylandSplash && m_waylandSplash->isActive())
        return;
    QScreen *scr = targetScreen ? targetScreen : m_targetScreen.data();
    if (!scr)
        scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    if (!scr)
        return;

    m_targetScreen = scr;
    if (QWindow *wh = windowHandle()) {
        if (wh->screen() != scr)
            wh->setScreen(scr);
    }

    const QRect avail = scr->availableGeometry();
    const QSize sz(
        width() > 0 ? width() : kSplashWidth,
        height() > 0 ? height() : kSplashHeight);
    const QPoint topLeft(
        avail.x() + (avail.width() - sz.width()) / 2,
        avail.y() + (avail.height() - sz.height()) / 2);
    move(topLeft);
    setPlatinumWindowPosition(this, topLeft);
}

void NetzacSplashScreen::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    centerOnScreen(m_targetScreen.data());
    QTimer::singleShot(0, this, [this]() {
        if (isVisible())
            centerOnScreen(m_targetScreen.data());
    });
    if (!m_timer.isActive())
        m_timer.start();
}

void NetzacSplashScreen::hideEvent(QHideEvent *event)
{
    m_timer.stop();
    QWidget::hideEvent(event);
}

void NetzacSplashScreen::advanceFrame()
{
    m_frame = (m_frame + 1) % 48;
    if (m_waylandSplash && m_waylandSplash->isActive()) {
        m_waylandSplash->present([this](QPainter &p, int w, int h) { paintSplash(p, w, h); });
        return;
    }
    update();
}

void NetzacSplashScreen::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    paintSplash(p, width(), height());
}

void NetzacSplashScreen::paintSplash(QPainter &p, int w, int h) const
{
    const int footerH = 58;
    const QRect skyRect(0, 0, w, h - footerH);

    // 1. Classic cosmic teal gradient sky
    QLinearGradient bg(0, 0, 0, skyRect.bottom());
    bg.setColorAt(0.0, QColor(QStringLiteral("#03141c")));
    bg.setColorAt(0.32, QColor(QStringLiteral("#0a4652")));
    bg.setColorAt(0.66, QColor(QStringLiteral("#1f828a")));
    bg.setColorAt(1.0, QColor(QStringLiteral("#0a3b46")));
    p.fillRect(skyRect, bg);

    p.save();
    p.setClipRect(skyRect);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Radial cosmic glow behind the helm horizon
    QRadialGradient glow(QPointF(w * 0.5, skyRect.bottom() - 28), 165.0);
    glow.setColorAt(0.0, QColor(180, 248, 250, 125));
    glow.setColorAt(0.45, QColor(72, 198, 204, 60));
    glow.setColorAt(1.0, QColor(10, 60, 72, 0));
    p.fillRect(skyRect, glow);

    // 2. Retro geometric vector constellation / projection lines
    p.setPen(QPen(QColor(195, 240, 240, 48), 1));
    const qreal rw = qreal(w);
    const qreal rbot = qreal(skyRect.bottom());
    const QLineF gridLines[] = {
        {0.0, 24.0, rw, 148.0}, {0.0, 96.0, rw, 24.0}, {42.0, 0.0, rw - 18.0, rbot},
        {rw - 36.0, 0.0, 14.0, rbot}, {0.0, 200.0, rw, 92.0}, {0.0, 265.0, rw, 340.0},
        {rw * 0.18, 0.0, rw * 0.72, rbot}, {rw * 0.84, 0.0, rw * 0.24, rbot},
    };
    for (const QLineF &ln : gridLines)
        p.drawLine(ln);

    // 3. Twinkling starfield + subtle shooting comet
    struct SplashStar {
        int x;
        int y;
        int phase;
        int radius;
    };
    static constexpr SplashStar kStars[] = {
        {24, 28, 0, 2},   {62, 54, 12, 1},  {210, 36, 24, 2}, {246, 72, 6, 1},
        {38, 128, 18, 1}, {238, 118, 30, 2},{18, 188, 36, 2}, {252, 196, 8, 1},
        {78, 198, 42, 1}, {198, 214, 16, 1},{44, 248, 22, 2}, {228, 258, 34, 1},
        {96, 232, 4, 1},  {172, 190, 28, 2},{138, 184, 14, 1},{64, 290, 40, 1},
    };
    p.setPen(Qt::NoPen);
    for (const SplashStar &st : kStars) {
        const int dist = qAbs(((m_frame + st.phase) % 48) - 24);
        const int alpha = 110 + (dist * 140) / 24;
        p.setBrush(QColor(235, 252, 255, alpha));
        p.drawEllipse(QPointF(st.x, st.y), st.radius * 0.8, st.radius * 0.8);
    }

    {
        const qreal ct = qreal(m_frame) / 48.0;
        const qreal hx = 92.0 - 52.0 * ct;
        const qreal hy = 186.0 + 30.0 * ct;
        const qreal tx = hx + 38.0;
        const qreal ty = hy - 22.0;
        QLinearGradient cGrad(hx, hy, tx, ty);
        cGrad.setColorAt(0.0, QColor(235, 255, 255, 220));
        cGrad.setColorAt(0.5, QColor(120, 225, 235, 110));
        cGrad.setColorAt(1.0, QColor(20, 110, 130, 0));
        p.setPen(QPen(QBrush(cGrad), 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(hx, hy), QPointF(tx, ty));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 240));
        p.drawEllipse(QPointF(hx, hy), 2.3, 2.3);
    }

    // 4. Lower ship's helm rising into the cosmic sky
    const QPointF helmCenter(w * 0.5, skyRect.bottom() + 6.0);
    const qreal outerRimR = 88.0;
    const qreal innerRimR = 68.0;
    const qreal spokeEndR = 132.0;

    // Outer white/cyan aura behind helm
    p.setPen(QPen(QColor(205, 250, 252, 95), 9.0, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(helmCenter, (outerRimR + innerRimR) * 0.5, (outerRimR + innerRimR) * 0.5);
    for (int s = 0; s < 8; ++s) {
        const qreal ang = qDegreesToRadians(s * 45.0 - 90.0);
        const QPointF p1(helmCenter.x() + qCos(ang) * 20.0, helmCenter.y() + qSin(ang) * 20.0);
        const QPointF p2(helmCenter.x() + qCos(ang) * spokeEndR, helmCenter.y() + qSin(ang) * spokeEndR);
        p.setPen(QPen(QColor(210, 250, 252, 85), 8.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(p1, p2);
    }

    // Dark teal metallic spokes + turned handles
    for (int s = 0; s < 8; ++s) {
        const qreal ang = qDegreesToRadians(s * 45.0 - 90.0);
        const qreal ca = qCos(ang);
        const qreal sa = qSin(ang);
        const QPointF pInner(helmCenter.x() + ca * 18.0, helmCenter.y() + sa * 18.0);
        const QPointF pOuter(helmCenter.x() + ca * (spokeEndR - 4.0), helmCenter.y() + sa * (spokeEndR - 4.0));
        p.setPen(QPen(QColor(QStringLiteral("#06262e")), 5.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(pInner, pOuter);
        p.setPen(QPen(QColor(QStringLiteral("#46a8b0")), 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(
            QPointF(pInner.x() - sa * 1.2, pInner.y() + ca * 1.2),
            QPointF(pOuter.x() - sa * 1.2, pOuter.y() + ca * 1.2));

        // Handle knob beyond the rim
        const QPointF hMid(helmCenter.x() + ca * (outerRimR + 24.0), helmCenter.y() + sa * (outerRimR + 24.0));
        p.setPen(QPen(QColor(QStringLiteral("#03151b")), 1.2));
        p.setBrush(QColor(QStringLiteral("#0d444e")));
        p.drawEllipse(hMid, 5.2, 5.2);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#92e4ea")));
        p.drawEllipse(QPointF(hMid.x() - 1.5, hMid.y() - 1.5), 1.8, 1.8);
    }

    // Helm rim & center hub
    p.setPen(QPen(QColor(QStringLiteral("#06262e")), 16.0));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(helmCenter, (outerRimR + innerRimR) * 0.5, (outerRimR + innerRimR) * 0.5);
    p.setPen(QPen(QColor(QStringLiteral("#4db4bc")), 2.0));
    p.drawEllipse(helmCenter, outerRimR + 1.0, outerRimR + 1.0);
    p.setPen(QPen(QColor(QStringLiteral("#256d76")), 1.5));
    p.drawEllipse(helmCenter, innerRimR - 1.0, innerRimR - 1.0);

    p.setPen(QPen(QColor(QStringLiteral("#6bd2d8")), 2.0));
    p.setBrush(QColor(QStringLiteral("#06262e")));
    p.drawEllipse(helmCenter, 22.0, 22.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(QStringLiteral("#56bbc2")));
    p.drawEllipse(helmCenter, 8.0, 8.0);
    p.restore();

    // 5. Centered Netzac animated throbber emblem at top
    const QRect emblemBox((w - 76) / 2, 18, 76, 76);
    p.fillRect(emblemBox.translated(2, 2), QColor(0, 0, 0, 120));
    p.setPen(QColor(QStringLiteral("#d8f4f6")));
    p.drawRect(emblemBox.adjusted(-1, -1, 0, 0));
    paintNetzacThrobberEmblem(p, emblemBox.adjusted(1, 1, -1, -1), m_frame, true, 0);

    // 6. Bold serif "Netzac Navigator" title below emblem
#if defined(Q_OS_WIN)
    QFont titleFont(QStringLiteral("Times New Roman"));
#else
    QFont titleFont(QStringLiteral("Nimbus Roman"));
#endif
    titleFont.setBold(true);
    titleFont.setPixelSize(27);
    p.setFont(titleFont);
    const QRect line1Rect(12, 102, w - 24, 30);
    p.setPen(QColor(QStringLiteral("#021014")));
    p.drawText(line1Rect.translated(2, 2), Qt::AlignCenter, QStringLiteral("Netzac"));
    p.setPen(QColor(QStringLiteral("#ffffff")));
    p.drawText(line1Rect, Qt::AlignCenter, QStringLiteral("Netzac"));

    titleFont.setPixelSize(29);
    p.setFont(titleFont);
    const QRect line2Rect(12, 132, w - 24, 34);
    p.setPen(QColor(QStringLiteral("#021014")));
    p.drawText(line2Rect.translated(2, 2), Qt::AlignCenter, QStringLiteral("Navigator"));
    p.setPen(QColor(QStringLiteral("#ffffff")));
    p.drawText(line2Rect, Qt::AlignCenter, QStringLiteral("Navigator"));

    // 7. Bottom solid black strip with copyright and version
    const QRect footerRect(0, h - footerH, w, footerH);
    p.fillRect(footerRect, QColor(QStringLiteral("#000000")));
    p.setPen(QColor(QStringLiteral("#2c747c")));
    p.drawLine(0, footerRect.top(), w - 1, footerRect.top());

    p.setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 9));
    p.setPen(QColor(QStringLiteral("#d0dcde")));
    p.drawText(
        footerRect.adjusted(10, 5, -10, -37),
        Qt::AlignCenter,
        QStringLiteral("Copyright \u00A9 2026 Lucas Guimar\u00E3es"));
    p.setPen(QColor(QStringLiteral("#90aeb2")));
    p.drawText(
        footerRect.adjusted(10, 21, -10, -21),
        Qt::AlignCenter,
        QStringLiteral("Netzac Navigator \u2014 ZacOS 9 Platinum Edition"));
    p.setFont(zacosFont(QStringLiteral("ZacOS 9 Views"), 8, true));
    p.setPen(QColor(QStringLiteral("#d8f4f6")));
    p.drawText(
        footerRect.adjusted(10, 38, -10, -5),
        Qt::AlignCenter,
        ztr("Version %1").arg(QStringLiteral(NETZAC_VERSION_DISPLAY)));

    // 8. Outer crisp 1px border
    p.setPen(QColor(QStringLiteral("#000000")));
    p.drawRect(0, 0, w - 1, h - 1);
}

PlatinumSitesSidebarRail::PlatinumSitesSidebarRail(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(26, 0);
    setMaximumSize(26, QWIDGETSIZE_MAX);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 10));
}

void PlatinumSitesSidebarRail::setItems(const QVector<Item> &items)
{
    m_items = items;
    if (m_activeIndex >= m_items.size())
        m_activeIndex = m_items.isEmpty() ? -1 : 0;
    m_hoveredTab = -1;
    update();
}

void PlatinumSitesSidebarRail::setExpanded(bool expanded)
{
    if (m_expanded == expanded)
        return;
    m_expanded = expanded;
    update();
}

void PlatinumSitesSidebarRail::setActiveIndex(int index)
{
    const int clamped = (index >= 0 && index < m_items.size()) ? index : -1;
    if (m_activeIndex == clamped)
        return;
    m_activeIndex = clamped;
    update();
}

void PlatinumSitesSidebarRail::computeGeometries(
    QRect *outToggleRect,
    QRect *outConfigRect,
    QVector<QRect> *outTabRects) const
{
    if (outToggleRect)
        *outToggleRect = QRect(3, 4, qMax(16, width() - 6), 20);
    if (outConfigRect)
        *outConfigRect = QRect(3, qMax(28, height() - 24), qMax(16, width() - 6), 20);

    if (!outTabRects)
        return;
    outTabRects->clear();
    if (m_items.isEmpty())
        return;

    const int topY = 28;
    const int bottomLimit = qMax(topY, height() - 28);
    const int availH = bottomLimit - topY;
    if (availH < 24)
        return;

    const QFontMetrics fm(font());
    QVector<int> heights;
    heights.reserve(m_items.size());
    int totalNeeded = 0;
    const int gap = 2;
    for (int i = 0; i < m_items.size(); ++i) {
        const int h = qBound(56, fm.horizontalAdvance(m_items.at(i).title) + 22, 132);
        heights.append(h);
        totalNeeded += h + (i > 0 ? gap : 0);
    }

    if (totalNeeded > availH) {
        const int totalGaps = gap * qMax(0, int(m_items.size()) - 1);
        const int usable = qMax(1, availH - totalGaps);
        const int rawSum = qMax(1, totalNeeded - totalGaps);
        for (int i = 0; i < heights.size(); ++i)
            heights[i] = qMax(36, (heights[i] * usable) / rawSum);
    }

    int y = topY;
    for (int i = 0; i < m_items.size(); ++i) {
        const int h = heights.at(i);
        if (y + 24 > bottomLimit)
            break;
        const int clampedH = qMin(h, bottomLimit - y);
        outTabRects->append(QRect(0, y, qMax(18, width() - 3), clampedH));
        y += clampedH + gap;
    }
}

void PlatinumSitesSidebarRail::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    QRect toggleRect;
    QRect configRect;
    QVector<QRect> tabRects;
    computeGeometries(&toggleRect, &configRect, &tabRects);
    const QPoint pos = event->pos();

    if (toggleRect.contains(pos)) {
        emit toggleExpandedRequested();
        return;
    }
    if (configRect.contains(pos)) {
        emit configureRequested();
        return;
    }
    for (int i = 0; i < tabRects.size(); ++i) {
        if (tabRects.at(i).contains(pos)) {
            emit itemClicked(i);
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void PlatinumSitesSidebarRail::mouseMoveEvent(QMouseEvent *event)
{
    QRect toggleRect;
    QRect configRect;
    QVector<QRect> tabRects;
    computeGeometries(&toggleRect, &configRect, &tabRects);
    const QPoint pos = event->pos();

    const bool hovToggle = toggleRect.contains(pos);
    const bool hovConfig = configRect.contains(pos);
    int hovTab = -1;
    if (!hovToggle && !hovConfig) {
        for (int i = 0; i < tabRects.size(); ++i) {
            if (tabRects.at(i).contains(pos)) {
                hovTab = i;
                break;
            }
        }
    }

    if (hovToggle != m_hoveredToggle || hovConfig != m_hoveredConfig || hovTab != m_hoveredTab) {
        m_hoveredToggle = hovToggle;
        m_hoveredConfig = hovConfig;
        m_hoveredTab = hovTab;
        if (hovToggle) {
            setToolTip(m_expanded ? ztr("Collapse Sites Sidebar") : ztr("Expand Sites Sidebar"));
        } else if (hovConfig) {
            setToolTip(ztr("Configure Sites Sidebar"));
        } else if (hovTab >= 0 && hovTab < m_items.size()) {
            const Item &it = m_items.at(hovTab);
            setToolTip(it.url.isEmpty() ? it.title : QStringLiteral("%1\n%2").arg(it.title, it.url));
        } else {
            setToolTip(QString());
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void PlatinumSitesSidebarRail::leaveEvent(QEvent *event)
{
    m_hoveredToggle = false;
    m_hoveredConfig = false;
    m_hoveredTab = -1;
    update();
    QWidget::leaveEvent(event);
}

void PlatinumSitesSidebarRail::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const PlatinumColors c = platinumColors(palette());

    p.fillRect(rect(), c.midlight);
    // Left edge border separating rail from viewport or expanded sidebar pane
    p.setPen(c.dark);
    p.drawLine(0, 0, 0, height() - 1);

    QRect toggleRect;
    QRect configRect;
    QVector<QRect> tabRects;
    computeGeometries(&toggleRect, &configRect, &tabRects);

    // Top expand/collapse button
    drawPlatinumBevelButton(p, toggleRect, palette(), true, false, m_hoveredToggle, this);
    {
        const int cx = toggleRect.center().x();
        const int cy = toggleRect.center().y();
        p.setPen(c.text);
        auto drawChevron = [&p](int tipX, int midY, int dir) {
            p.drawPoint(tipX, midY);
            p.drawPoint(tipX - dir, midY - 1);
            p.drawPoint(tipX - dir, midY + 1);
            p.drawPoint(tipX - dir * 2, midY - 2);
            p.drawPoint(tipX - dir * 2, midY + 2);
            p.drawPoint(tipX - dir * 3, midY - 3);
            p.drawPoint(tipX - dir * 3, midY + 3);
        };
        if (m_expanded) {
            drawChevron(cx + 1, cy, +1);
            drawChevron(cx + 4, cy, +1);
        } else {
            drawChevron(cx - 4, cy, -1);
            drawChevron(cx, cy, -1);
        }
    }

    // Bottom configure (+) button
    drawPlatinumBevelButton(p, configRect, palette(), true, false, m_hoveredConfig, this);
    {
        const int cx = configRect.center().x();
        const int cy = configRect.center().y();
        p.setPen(c.text);
        p.drawLine(cx - 3, cy, cx + 3, cy);
        p.drawLine(cx, cy - 3, cx, cy + 3);
    }

    // Vertical IE5-Mac-style folder tabs along the right edge
    for (int i = 0; i < tabRects.size() && i < m_items.size(); ++i) {
        const QRect &r = tabRects.at(i);
        const bool active = m_expanded && (i == m_activeIndex);
        const bool hovered = (i == m_hoveredTab);

        const QColor fill = active
            ? c.highlight
            : (hovered ? c.midlight : c.button);
        p.fillRect(r.adjusted(0, 1, -1, -1), fill);

        // Chamfered right-edge classic Platinum folder tab border
        p.setPen(c.shadow);
        p.drawLine(r.left(), r.top(), r.right() - 2, r.top());
        p.drawPoint(r.right() - 1, r.top() + 1);
        p.drawLine(r.right(), r.top() + 2, r.right(), r.bottom() - 2);
        p.drawPoint(r.right() - 1, r.bottom() - 1);
        p.drawLine(r.left(), r.bottom(), r.right() - 2, r.bottom());

        p.setPen(active ? c.highlight.lighter(130) : c.midlight);
        p.drawLine(r.left() + (active ? 0 : 1), r.top() + 1, r.right() - 2, r.top() + 1);

        p.setPen(active ? c.highlight.darker(125) : c.dark);
        p.drawLine(r.right() - 1, r.top() + 2, r.right() - 1, r.bottom() - 2);
        p.drawLine(r.left() + (active ? 0 : 1), r.bottom() - 1, r.right() - 2, r.bottom() - 1);

        if (active) {
            p.fillRect(r.left(), r.top() + 1, 2, r.height() - 2, c.highlight);
        } else {
            p.setPen(c.dark);
            p.drawLine(r.left(), r.top(), r.left(), r.bottom());
        }

        // Vertical text rotated 90 degrees clockwise (reading top-to-bottom like IE5 Mac)
        QFont f = font();
        f.setBold(active);
        p.setFont(f);
        const QString elided = p.fontMetrics().elidedText(
            m_items.at(i).title, Qt::ElideRight, qMax(12, r.height() - 12));
        p.setPen(active ? palette().color(QPalette::HighlightedText) : c.text);

        p.save();
        p.translate(r.center().x() + 1, r.center().y());
        p.rotate(90.0);
        p.drawText(
            QRect(-r.height() / 2 + 4, -r.width() / 2, qMax(12, r.height() - 8), r.width()),
            Qt::AlignCenter,
            elided);
        p.restore();
    }
}
