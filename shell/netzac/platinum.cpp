#include "platinum.h"

#include "zacos9theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QList>
#include <QPen>
#include <QPoint>
#include <QPolygon>
#include <QSet>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOptionButton>
#include <QWidget>
#include <QWindow>

#include <cstddef>

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_WAYLAND_CLIENT) && QT_CONFIG(wayland)
#include <QtGui/qguiapplication_platform.h>
#include <cstring>
#include <wayland-client.h>
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0) && __has_include(<qpa/qplatformnativeinterface.h>)
#include <qpa/qplatformnativeinterface.h>
#endif
#endif

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_QT_DBUS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <utility>
#endif

namespace
{

    NetzacPreferences::UiFontMode s_uiFontMode = NetzacPreferences::UiFontMode::NetzacDefault;
    QList<int> s_embeddedZacosFontIds;
    QList<int> s_embeddedCloecoalFontIds;
    QSet<QString> s_assignedUiFontFamilies;

    template <std::size_t N>
    void setBundledFontListEnabled(
        bool enabled,
        const char *const (&paths)[N],
        QList<int> &ids)
    {
        if (enabled)
        {
            if (ids.isEmpty())
            {
                for (const char *path : paths)
                {
                    const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(path));
                    if (id >= 0)
                        ids.append(id);
                }
            }
        }
        else
        {
            for (int id : ids)
                QFontDatabase::removeApplicationFont(id);
            ids.clear();
        }
    }

    QFont systemUiFont()
    {
        QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
        if (font.family().isEmpty())
            font = QFont(QStringLiteral("Sans Serif"));
        return font;
    }

} // namespace

void setUiFontMode(NetzacPreferences::UiFontMode mode)
{
    s_uiFontMode = mode;

    bool needZacos = false;
    bool needCloecoal = false;
    switch (mode)
    {
    case NetzacPreferences::UiFontMode::BundledZacos9:
        needZacos = true;
        break;
    case NetzacPreferences::UiFontMode::BundledCloecoal:
        needCloecoal = true;
        break;
    case NetzacPreferences::UiFontMode::SystemFont:
        break;
    case NetzacPreferences::UiFontMode::NetzacDefault:
#if defined(Q_OS_WIN)
        needCloecoal = true;
#endif
        break;
    }

    static constexpr const char *kZacosFontPaths[] = {
        ":/netzac/fonts/ZacOS9System-Regular.ttf",
        ":/netzac/fonts/ZacOS9System-Italic.ttf",
        ":/netzac/fonts/ZacOS9Views-Regular.ttf",
        ":/netzac/fonts/ZacOS9Views-Italic.ttf",
    };
    static constexpr const char *kCloecoalFontPaths[] = {
        ":/netzac/html/global/Cloecoal-Regular.ttf",
        ":/netzac/html/global/Cloecoal-Italic.ttf",
    };

    setBundledFontListEnabled(needZacos, kZacosFontPaths, s_embeddedZacosFontIds);
    setBundledFontListEnabled(needCloecoal, kCloecoalFontPaths, s_embeddedCloecoalFontIds);
}

NetzacPreferences::UiFontMode activeUiFontMode()
{
    return s_uiFontMode;
}

QFont zacosFont(const QString &preferred, int pixelSize, bool bold)
{
    const QStringList famList = QFontDatabase::families();
    const QSet<QString> available(famList.begin(), famList.end());
    QFont font;
    QFont::StyleStrategy strategy = QFont::PreferDefault;

    const auto selectZacosOrFallback = [&](bool *selectedZacos)
    {
        if (available.contains(preferred))
        {
            font = QFont(preferred);
            *selectedZacos = (preferred == QLatin1String("ZacOS 9 System")
                              || preferred == QLatin1String("ZacOS 9 Views"));
        }
        else if (available.contains(QStringLiteral("ZacOS 9 System")))
        {
            font = QFont(QStringLiteral("ZacOS 9 System"));
            *selectedZacos = true;
        }
        else if (available.contains(QStringLiteral("ZacOS 9 Views")))
        {
            font = QFont(QStringLiteral("ZacOS 9 Views"));
            *selectedZacos = true;
        }
        else
        {
            font = systemUiFont();
            *selectedZacos = false;
        }
    };

    const auto selectCloecoalOrFallback = [&](bool *selectedCloecoal)
    {
        if (available.contains(QStringLiteral("Cloecoal")))
        {
            font = QFont(QStringLiteral("Cloecoal"));
            *selectedCloecoal = true;
        }
        else
        {
            font = systemUiFont();
            *selectedCloecoal = false;
        }
    };

    switch (s_uiFontMode)
    {
    case NetzacPreferences::UiFontMode::BundledZacos9:
    {
        bool selectedZacos = false;
        selectZacosOrFallback(&selectedZacos);
        strategy = selectedZacos ? QFont::NoAntialias : QFont::PreferDefault;
        break;
    }
    case NetzacPreferences::UiFontMode::BundledCloecoal:
    {
        bool selectedCloecoal = false;
        selectCloecoalOrFallback(&selectedCloecoal);
        strategy = selectedCloecoal ? QFont::PreferAntialias : QFont::PreferDefault;
        break;
    }
    case NetzacPreferences::UiFontMode::SystemFont:
        font = systemUiFont();
        strategy = QFont::PreferDefault;
        break;
    case NetzacPreferences::UiFontMode::NetzacDefault:
#if defined(Q_OS_WIN)
    {
        bool selectedCloecoal = false;
        selectCloecoalOrFallback(&selectedCloecoal);
        strategy = selectedCloecoal ? QFont::PreferAntialias : QFont::PreferDefault;
    }
#else
    {
        bool selectedZacos = false;
        selectZacosOrFallback(&selectedZacos);
        strategy = selectedZacos ? QFont::NoAntialias : QFont::PreferDefault;
    }
#endif
        break;
    }

    font.setPixelSize(pixelSize);
    font.setBold(bold);
    font.setStyleStrategy(strategy);
    if (!font.family().isEmpty())
        s_assignedUiFontFamilies.insert(font.family());
    return font;
}

QFont zacosMonoFont(int pixelSize)
{
    const QStringList famList = QFontDatabase::families();
    const QSet<QString> available(famList.begin(), famList.end());
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    static constexpr const char *kPreferredMono[] = {
        "ZacOS 9 Mono",
        "ZacOS 9 Fixed",
        "Nimbus Mono PS",
        "Liberation Mono",
        "DejaVu Sans Mono",
    };
    for (const char *candidate : kPreferredMono)
    {
        const QString name = QString::fromLatin1(candidate);
        if (available.contains(name))
        {
            font = QFont(name);
            break;
        }
    }
    font.setFixedPitch(true);
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(pixelSize);
#if defined(Q_OS_WIN)
    font.setStyleStrategy(QFont::PreferAntialias);
#else
    font.setStyleStrategy(QFont::NoAntialias);
#endif
    return font;
}

namespace
{

    QString zacos9StyleKey()
    {
        const QStringList keys = QStyleFactory::keys();
        for (const QString &key : keys)
        {
            if (key.compare(QStringLiteral("zacos9"), Qt::CaseInsensitive) == 0)
                return key;
        }
        return QString();
    }

    QPalette makePlatinumLightPalette()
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

    QPalette makePlatinumDarkPalette()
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

    NetzacPreferences::UiTheme s_activeTheme = NetzacPreferences::UiTheme::Platinum;

    bool isInsideWebEngineView(const QWidget *widget)
    {
        for (const QWidget *w = widget; w; w = w->parentWidget())
        {
            if (w->inherits("QWebEngineView"))
                return true;
        }
        return false;
    }

    QColor blendColor(const QColor &a, const QColor &b, qreal t)
    {
        const qreal u = qBound<qreal>(0.0, t, 1.0);
        return QColor(
            qRound(a.red() + (b.red() - a.red()) * u),
            qRound(a.green() + (b.green() - a.green()) * u),
            qRound(a.blue() + (b.blue() - a.blue()) * u));
    }

    void refreshWidgetUiFont(QWidget *w)
    {
        if (!w || !w->testAttribute(Qt::WA_SetFont))
            return;
        const QFont cur = w->font();
        if (cur.fixedPitch())
            return;
        const QString fam = cur.family();
        const bool isUiFont =
            fam == QLatin1String("ZacOS 9 System")
            || fam == QLatin1String("ZacOS 9 Views")
            || fam == QLatin1String("Cloecoal")
            || fam == QLatin1String("Sans Serif")
            || fam == systemUiFont().family()
            || s_assignedUiFontFamilies.contains(fam);
        if (!isUiFont)
            return;
        const QString preferred =
            (fam == QLatin1String("ZacOS 9 Views") || (fam != QLatin1String("ZacOS 9 System") && cur.pixelSize() > 0 && cur.pixelSize() <= 9))
                ? QStringLiteral("ZacOS 9 Views")
                : QStringLiteral("ZacOS 9 System");
        QFont updated = zacosFont(preferred, cur.pixelSize() > 0 ? cur.pixelSize() : 12, cur.bold());
        updated.setItalic(cur.italic());
        w->setFont(updated);
    }

} // namespace

bool hasZacos9Style()
{
    return !zacos9StyleKey().isEmpty();
}

NetzacPreferences::UiTheme activeUiTheme()
{
    return s_activeTheme;
}

void applyZacos9Theme(QApplication &app, NetzacPreferences::UiTheme theme)
{
    static QString s_initialStyle;
    if (s_initialStyle.isEmpty() && app.style())
        s_initialStyle = app.style()->objectName();

    const QString zacosKey = zacos9StyleKey();
    const bool onZacos = !zacosKey.isEmpty();
    NetzacPreferences::UiTheme effective = theme;
    if (!onZacos && effective == NetzacPreferences::UiTheme::Platinum)
        effective = NetzacPreferences::UiTheme::Zacos9;

    s_activeTheme = effective;

    for (QWidget *w : QApplication::topLevelWidgets())
    {
        if (w)
            w->setStyle(nullptr);
    }

    switch (effective)
    {
    case NetzacPreferences::UiTheme::Platinum:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->unsetColorScheme();
#endif
        if (onZacos)
            app.setStyle(zacosKey);
        if (app.style())
        {
            QPalette pal = app.style()->standardPalette();
            app.style()->polish(pal);
            app.setPalette(pal);
        }
        app.setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
        break;
    case NetzacPreferences::UiTheme::Zacos9:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
        app.setStyle(new NetzacZacos9Style());
        if (app.style())
        {
            QPalette pal = app.style()->standardPalette();
            app.style()->polish(pal);
            app.setPalette(pal);
        }
        else
        {
            app.setPalette(makePlatinumLightPalette());
        }
        app.setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
        break;
    case NetzacPreferences::UiTheme::Light:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
#if defined(Q_OS_WIN)
        if (!s_initialStyle.isEmpty())
            app.setStyle(s_initialStyle);
        if (app.style())
            app.setPalette(app.style()->standardPalette());
#else
        app.setStyle(QStringLiteral("Fusion"));
        app.setPalette(makePlatinumLightPalette());
#endif
        app.setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
        break;
    case NetzacPreferences::UiTheme::Dark:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#endif
        app.setStyle(QStringLiteral("Fusion"));
        app.setPalette(makePlatinumDarkPalette());
        app.setFont(zacosFont(QStringLiteral("ZacOS 9 System"), 12));
        break;
    }

    for (QWidget *w : QApplication::topLevelWidgets())
    {
        if (!w)
            continue;
        const bool isPrivate = w->property("netzacPrivateWindow").toBool();
        const QPalette targetPal = isPrivate
                                       ? makePrivateWindowPalette(app.palette())
                                       : app.palette();
        w->setPalette(targetPal);
        refreshWidgetUiFont(w);
        w->update();
        for (QWidget *child : w->findChildren<QWidget *>())
        {
            if (isInsideWebEngineView(child))
                continue;
            if (isPrivate)
                child->setPalette(targetPal);
            refreshWidgetUiFont(child);
            child->update();
        }
    }
}

QPalette makePrivateWindowPalette(const QPalette &basePalette)
{
    QPalette pal = basePalette;
    const bool isLight = basePalette.color(QPalette::Window).lightness() >= 128;
    if (isLight)
    {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#dcd0ec")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#d2c3e6")));
        pal.setColor(QPalette::Light, QColor(QStringLiteral("#f6f0ff")));
        pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#eae2f6")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#b29ec9")));
        pal.setColor(QPalette::Dark, QColor(QStringLiteral("#836ca3")));
        pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#2c1f44")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#685096")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#1a102b")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#1a102b")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#1a102b")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f2ecfa")));
        const QColor disabledText(QStringLiteral("#6b5c82"));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
        pal.setColor(QPalette::Disabled, QPalette::Text, disabledText);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    }
    else
    {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#3b2d52")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#4a3966")));
        pal.setColor(QPalette::Light, QColor(QStringLiteral("#685096")));
        pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#544173")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#312445")));
        pal.setColor(QPalette::Dark, QColor(QStringLiteral("#211730")));
        pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#120b1c")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#8b72ba")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::WindowText, QColor(QStringLiteral("#f2ebff")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#f2ebff")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#f2ebff")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#261c36")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#2f2342")));
        const QColor disabledText(QStringLiteral("#9a8bb5"));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
        pal.setColor(QPalette::Disabled, QPalette::Text, disabledText);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    }
    return pal;
}

PlatinumColors platinumColors(const QPalette &palette)
{
    return PlatinumColors{
        palette.color(QPalette::Window),
        palette.color(QPalette::Button),
        palette.color(QPalette::Light),
        palette.color(QPalette::Midlight),
        palette.color(QPalette::Mid),
        palette.color(QPalette::Dark),
        palette.color(QPalette::Shadow),
        palette.color(QPalette::WindowText),
        palette.color(QPalette::Base),
        palette.color(QPalette::Highlight),
        palette.color(QPalette::Disabled, QPalette::WindowText),
    };
}

QPixmap makeDisabledPixmap(const QPixmap &pm)
{
    QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y)
    {
        for (int x = 0; x < img.width(); ++x)
        {
            const QColor c = img.pixelColor(x, y);
            if (c.alpha() == 0)
                continue;
            const int lum = int(0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue());
            const int muted = 128 + (lum - 128) / 2;
            img.setPixelColor(x, y, QColor(muted, muted, muted, qMin(c.alpha(), 170)));
        }
    }
    return QPixmap::fromImage(img);
}

QPixmap makeNavIcon(const QString &name, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    if (size != 20)
        p.scale(size / 20.0, size / 20.0);

    const QColor black(QStringLiteral("#000000"));
    const QColor white(QStringLiteral("#ffffff"));
    const QColor shadow(0, 0, 0, 44);

    // Classic Mac OS 7/8 Navigator purple & soft pink Platinum palette
    const QColor purple(QStringLiteral("#685096"));
    const QColor purpleLight(QStringLiteral("#8b72ba"));
    const QColor purpleMid(QStringLiteral("#a98fd6"));
    const QColor purpleDark(QStringLiteral("#3b2a5e"));
    const QColor lavender(QStringLiteral("#e4daf2"));
    const QColor lavenderLight(QStringLiteral("#f2ecff"));
    const QColor pinkLight(QStringLiteral("#f4c6e7"));
    const QColor pinkSoft(QStringLiteral("#ffe3f5"));
    const QColor gold(QStringLiteral("#f2c230"));
    const QColor goldDark(QStringLiteral("#996600"));
    const QColor red(QStringLiteral("#cc2222"));
    const QColor redLight(QStringLiteral("#ff7766"));
    const QColor mintHi(QStringLiteral("#d8ffea"));
    const QColor mint(QStringLiteral("#88e6b0"));
    const QColor emerald(QStringLiteral("#48aa70"));
    const QColor emeraldDark(QStringLiteral("#266840"));
    const QColor cream(QStringLiteral("#ffffdd"));
    const QColor yellow(QStringLiteral("#ffee66"));
    const QColor grass(QStringLiteral("#44aa44"));
    const QColor grassDark(QStringLiteral("#226622"));

    // Authentic Mac OS 7/8 ordered 2x2 checkerboard dither helpers
    const auto ditherRect = [&](const QRect &r, const QColor &c1, const QColor &c2) {
        for (int y = r.top(); y <= r.bottom(); ++y) {
            for (int x = r.left(); x <= r.right(); ++x) {
                p.setPen(((x + y) & 1) == 0 ? c1 : c2);
                p.drawPoint(x, y);
            }
        }
    };
    const auto ditherPolygon = [&](const QPolygon &poly, const QColor &c1, const QColor &c2) {
        p.save();
        p.setClipRegion(QRegion(poly));
        ditherRect(poly.boundingRect(), c1, c2);
        p.restore();
    };

    if (name == QLatin1String("back"))
    {
        // Classic 3D beveled mint-emerald arrow pointing left with 2x2 dithering
        const QPolygon arrow({
            QPoint(2, 10),
            QPoint(9, 3),
            QPoint(9, 7),
            QPoint(16, 7),
            QPoint(16, 13),
            QPoint(9, 13),
            QPoint(9, 17),
        });
        // Subtle ground shadow
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawPolygon(arrow.translated(1, 1));

        // Base fill + ordered 2x2 mint/emerald dither
        p.setPen(black);
        p.setBrush(mint);
        p.drawPolygon(arrow);
        ditherPolygon(
            QPolygon({QPoint(3, 10), QPoint(9, 4), QPoint(9, 16)}),
            mint,
            emerald);
        ditherRect(QRect(9, 8, 7, 5), mint, emerald);

        // Crisp top-left highlight & bottom-right bevel
        p.setPen(white);
        p.drawLine(3, 9, 8, 4);
        p.drawLine(9, 8, 15, 8);
        p.setPen(mintHi);
        p.drawLine(4, 10, 8, 6);
        p.drawLine(9, 9, 14, 9);
        p.setPen(emeraldDark);
        p.drawLine(9, 12, 15, 12);
        p.drawLine(4, 11, 8, 15);
        p.drawLine(15, 8, 15, 12);

        // Re-stroke crisp 1px black outline
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(arrow);
    }
    else if (name == QLatin1String("forward"))
    {
        // Matching 3D beveled mint-emerald arrow pointing right with 2x2 dithering
        const QPolygon arrow({
            QPoint(17, 10),
            QPoint(10, 3),
            QPoint(10, 7),
            QPoint(3, 7),
            QPoint(3, 13),
            QPoint(10, 13),
            QPoint(10, 17),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawPolygon(arrow.translated(1, 1));

        p.setPen(black);
        p.setBrush(mint);
        p.drawPolygon(arrow);
        ditherPolygon(
            QPolygon({QPoint(16, 10), QPoint(10, 4), QPoint(10, 16)}),
            mint,
            emerald);
        ditherRect(QRect(4, 8, 6, 5), mint, emerald);

        p.setPen(white);
        p.drawLine(4, 8, 10, 8);
        p.drawLine(11, 4, 15, 8);
        p.setPen(mintHi);
        p.drawLine(4, 9, 10, 9);
        p.drawLine(11, 6, 14, 9);
        p.setPen(emeraldDark);
        p.drawLine(4, 12, 10, 12);
        p.drawLine(11, 15, 15, 11);
        p.drawLine(11, 11, 11, 15);

        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(arrow);
    }
    else if (name == QLatin1String("reload"))
    {
        // Classic Netscape Mac 3D curled Navigator lavender-purple ribbon loop
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawRect(8, 5, 10, 12);
        p.drawRect(5, 14, 12, 4);

        // 1. Deep purple back vertical loop (right side)
        const QPolygon backCurve({
            QPoint(9, 2),
            QPoint(14, 2),
            QPoint(16, 4),
            QPoint(16, 14),
            QPoint(13, 17),
            QPoint(9, 17),
            QPoint(9, 13),
            QPoint(12, 13),
            QPoint(12, 6),
            QPoint(9, 6),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(purple);
        p.drawPolygon(backCurve);
        ditherPolygon(backCurve, purple, purpleDark);
        p.setPen(purpleLight);
        p.drawLine(13, 5, 13, 13);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(backCurve);

        // 2. Lower curled lavender ribbon coming forward at the bottom
        const QPolygon lowerCurl({
            QPoint(4, 12),
            QPoint(12, 12),
            QPoint(12, 17),
            QPoint(6, 17),
            QPoint(4, 15),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(lavender);
        p.drawPolygon(lowerCurl);
        ditherRect(QRect(5, 13, 7, 3), lavender, purpleMid);
        p.setPen(white);
        p.drawLine(5, 13, 11, 13);
        p.setPen(purple);
        p.drawLine(6, 16, 11, 16);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(lowerCurl);

        // 3. Upper lavender ribbon arch curving into a crisp downward-left arrowhead
        const QPolygon topBand({
            QPoint(6, 2),
            QPoint(12, 2),
            QPoint(13, 4),
            QPoint(9, 6),
            QPoint(5, 6),
            QPoint(5, 4),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(lavender);
        p.drawPolygon(topBand);
        ditherRect(QRect(6, 3, 6, 3), lavenderLight, purpleMid);
        p.setPen(white);
        p.drawLine(6, 3, 11, 3);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(topBand);

        // Solid crisp downward-left arrowhead over clean interior
        const QPolygon head({
            QPoint(2, 6),
            QPoint(11, 6),
            QPoint(6, 11),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(lavenderLight);
        p.drawPolygon(head);
        ditherRect(QRect(4, 7, 5, 2), lavenderLight, purpleMid);
        p.setPen(white);
        p.drawLine(4, 7, 9, 7);
        p.setPen(purpleLight);
        p.drawPoint(6, 9);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(head);
    }
    else if (name == QLatin1String("home"))
    {
        // Classic Mac OS 7/8 Platinum cottage with 2x2 dithered purple roof & garden
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawRect(5, 10, 13, 9);

        // Chimney on upper right slope
        p.setPen(black);
        p.setBrush(purple);
        p.drawRect(13, 2, 2, 5);
        p.setPen(purpleMid);
        p.drawLine(14, 3, 14, 5);

        // Bright sunlit front wall (x: 4..11, y: 9..17)
        p.setPen(black);
        p.setBrush(lavenderLight);
        p.drawRect(4, 9, 8, 8);
        ditherRect(QRect(5, 10, 6, 7), lavenderLight, lavender);
        p.setPen(white);
        p.drawLine(5, 10, 5, 16);
        p.drawLine(5, 10, 10, 10);

        // Shaded 3D right side wall (x: 12..16, y: 9..17)
        p.setPen(black);
        p.setBrush(purpleMid);
        p.drawRect(12, 9, 4, 8);
        ditherRect(QRect(13, 10, 3, 7), purpleMid, purpleLight);
        p.setPen(purple);
        p.drawLine(15, 10, 15, 16);

        // Pitched gable roof with crisp 2x2 purple dither & sunlit left slope
        const QPolygon roof({
            QPoint(8, 2),
            QPoint(17, 9),
            QPoint(2, 9),
        });
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(roof);
        ditherPolygon(QPolygon({QPoint(8, 3), QPoint(15, 8), QPoint(4, 8)}), purpleLight, purple);
        // Sunlit triangular gable highlight
        p.setPen(white);
        p.drawLine(3, 8, 7, 4);
        p.setPen(pinkLight);
        p.drawLine(4, 8, 8, 4);
        p.setPen(purpleDark);
        p.drawLine(9, 4, 15, 8);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(roof);

        // Front door (centered on front wall) with gold doorknob + tiny side window
        p.setPen(black);
        p.setBrush(purpleDark);
        p.drawRect(6, 12, 3, 5);
        p.setPen(purple);
        p.drawLine(7, 13, 7, 16);
        p.setPen(gold);
        p.drawPoint(8, 15);

        p.setPen(black);
        p.setBrush(pinkSoft);
        p.drawRect(13, 11, 2, 2);

        // Tiny green grass tufts & red/pink blossoms along bottom corners
        p.setPen(grassDark);
        p.drawLine(2, 17, 5, 17);
        p.drawLine(15, 17, 18, 17);
        p.setPen(grass);
        p.drawPoint(2, 16);
        p.drawPoint(4, 16);
        p.drawPoint(16, 16);
        p.drawPoint(18, 16);
        p.setPen(red);
        p.drawPoint(3, 16);
        p.drawPoint(17, 16);
        p.setPen(pinkLight);
        p.drawPoint(1, 17);
    }
    else if (name == QLatin1String("find"))
    {
        // Diagonal 3D Navigator purple flashlight projecting a dithered yellow light beam
        // Dithered warm glowing light cone to upper-right
        const QPolygon beam({
            QPoint(10, 4),
            QPoint(18, 1),
            QPoint(18, 10),
            QPoint(13, 8),
        });
        ditherPolygon(beam, yellow, cream);
        p.setPen(white);
        p.drawPoint(15, 3);
        p.drawPoint(17, 5);
        p.drawPoint(14, 6);
        p.setPen(yellow);
        p.drawPoint(17, 2);
        p.drawPoint(18, 7);
        p.drawPoint(13, 2);

        // Soft cast shadow under flashlight
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawPolygon(QPolygon({QPoint(4, 17), QPoint(14, 9), QPoint(15, 11), QPoint(6, 18)}));

        // Flashlight barrel (diagonal) + flared reflector head
        const QPolygon body({
            QPoint(2, 14),
            QPoint(8, 8),
            QPoint(9, 5),
            QPoint(14, 9),
            QPoint(11, 11),
            QPoint(5, 17),
        });
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(body);
        ditherPolygon(
            QPolygon({QPoint(3, 14), QPoint(9, 7), QPoint(12, 9), QPoint(5, 16)}),
            purpleMid,
            purple);
        // Sunlit white specular stripe along barrel top & glowing yellow lens rim
        p.setPen(white);
        p.drawLine(4, 13, 9, 8);
        p.setPen(lavenderLight);
        p.drawLine(9, 6, 12, 8);
        p.setPen(purpleDark);
        p.drawLine(5, 16, 11, 10);
        p.setPen(yellow);
        p.drawLine(10, 6, 13, 9);
        // Small power switch bump on top of barrel
        p.setPen(black);
        p.drawPoint(6, 9);
        p.setPen(pinkLight);
        p.drawPoint(7, 9);
        // Re-stroke crisp 1px black outline
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(body);
    }
    else if (name == QLatin1String("print"))
    {
        // Classic 3D isometric Navigator purple/lavender desktop printer with cream paper
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawRect(3, 10, 16, 8);

        // Cream paper rising cleanly from top feeder
        p.setPen(black);
        p.setBrush(cream);
        p.drawRect(5, 2, 9, 6);
        p.setPen(white);
        p.drawLine(6, 3, 6, 7);
        p.drawLine(6, 3, 13, 3);
        p.setPen(goldDark);
        p.drawLine(7, 4, 11, 4);
        p.drawLine(7, 6, 12, 6);

        // Top deck bevel
        const QPolygon topDeck({
            QPoint(2, 10),
            QPoint(5, 7),
            QPoint(15, 7),
            QPoint(18, 10),
        });
        p.setPen(black);
        p.setBrush(lavender);
        p.drawPolygon(topDeck);
        ditherPolygon(topDeck, lavenderLight, purpleMid);
        p.setPen(white);
        p.drawLine(3, 10, 5, 8);
        p.drawLine(6, 8, 14, 8);

        // Main printer body front face + right shaded bezel
        p.setPen(black);
        p.setBrush(purpleMid);
        p.drawRect(2, 10, 16, 7);
        ditherRect(QRect(3, 11, 11, 5), lavender, purpleMid);
        ditherRect(QRect(14, 11, 3, 5), purpleLight, purple);
        p.setPen(white);
        p.drawLine(3, 11, 13, 11);
        p.setPen(purpleDark);
        p.drawLine(3, 16, 17, 16);

        // Dark paper output tray slot & front status LEDs (amber + green)
        p.setPen(black);
        p.setBrush(purpleDark);
        p.drawRect(4, 13, 8, 2);
        p.setPen(white);
        p.drawLine(5, 14, 10, 14);
        p.setPen(gold);
        p.drawPoint(13, 13);
        p.setPen(grass);
        p.drawPoint(15, 13);

        // Bottom base edge
        p.setPen(black);
        p.drawLine(4, 17, 15, 17);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(topDeck);
        p.drawRect(2, 10, 16, 7);
    }
    else if (name == QLatin1String("pdf"))
    {
        // Classic vertical Mac OS dog-eared document with Navigator plum PDF badge
        const QPolygon sheet({
            QPoint(3, 1),
            QPoint(12, 1),
            QPoint(16, 5),
            QPoint(16, 18),
            QPoint(3, 18),
        });
        p.setPen(black);
        p.setBrush(white);
        p.drawPolygon(sheet);
        p.setPen(pinkSoft);
        p.drawLine(4, 2, 11, 2);
        p.drawLine(4, 2, 4, 17);

        const QPolygon fold({QPoint(12, 1), QPoint(16, 5), QPoint(12, 5)});
        p.setPen(black);
        p.setBrush(lavender);
        p.drawPolygon(fold);

        p.setPen(purpleLight);
        p.drawLine(5, 4, 10, 4);
        p.drawLine(5, 6, 13, 6);

        // Berry-plum PDF label banner
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#8b3a82")));
        p.drawRect(2, 8, 15, 8);
        p.setPen(pinkLight);
        p.drawLine(3, 9, 16, 9);
        p.setPen(purpleDark);
        p.drawLine(3, 15, 16, 15);

        // Crisp 3x5 white pixel letters: P D F
        p.setPen(white);
        // P
        p.drawLine(4, 10, 4, 14);
        p.drawLine(4, 10, 6, 10);
        p.drawLine(4, 12, 6, 12);
        p.drawPoint(6, 11);
        // D
        p.drawLine(8, 10, 8, 14);
        p.drawLine(8, 10, 9, 10);
        p.drawLine(8, 14, 9, 14);
        p.drawLine(10, 11, 10, 13);
        // F
        p.drawLine(12, 10, 12, 14);
        p.drawLine(12, 10, 14, 10);
        p.drawLine(12, 12, 13, 12);
    }
    else if (name == QLatin1String("security_open") || name == QLatin1String("security_locked"))
    {
        const bool locked = (name == QLatin1String("security_locked"));
        const QColor lavenderFace(QStringLiteral("#d9d0eb"));
        const QColor plum(QStringLiteral("#8b3a82"));
        const QColor berry(QStringLiteral("#b84a62"));
        const QColor goldLight(QStringLiteral("#fff4aa"));
        p.setPen(QPen(black, 1));
        if (locked)
        {
            // Closed metallic silver-lavender U-shackle
            p.setBrush(lavenderFace);
            p.drawRect(6, 3, 7, 6);
            p.fillRect(7, 2, 6, 2, black);
            p.fillRect(7, 3, 6, 6, lavenderFace);
            p.fillRect(7, 3, 2, 6, white);
            p.fillRect(7, 3, 5, 1, white);
            p.fillRect(9, 5, 2, 4, purpleDark);
            p.drawPoint(6, 2);
            p.drawPoint(13, 2);
            p.drawLine(6, 3, 6, 8);
            p.drawLine(13, 3, 13, 8);

            // Gleaming gold beveled body with 3 horizontal ridges
            p.setPen(black);
            p.setBrush(gold);
            p.drawRect(4, 9, 11, 8);
            p.setPen(goldLight);
            p.drawLine(5, 10, 14, 10);
            p.drawLine(5, 10, 5, 16);
            p.setPen(goldDark);
            p.drawLine(14, 10, 14, 16);
            p.drawLine(5, 16, 14, 16);
            p.drawLine(7, 11, 12, 11);
            p.drawLine(7, 13, 12, 13);
            p.drawLine(7, 15, 12, 15);
            p.setPen(goldLight);
            p.drawLine(7, 12, 12, 12);
            p.drawLine(7, 14, 12, 14);
            p.drawPoint(2, 6);
            p.drawPoint(17, 6);
        }
        else
        {
            // Thick silver-lavender U-shackle swung OPEN to the right
            p.setPen(black);
            p.drawLine(10, 3, 10, 9);
            p.drawLine(11, 2, 16, 2);
            p.drawLine(17, 3, 17, 7);
            p.drawLine(15, 7, 17, 7);
            p.setPen(white);
            p.drawLine(11, 3, 15, 3);
            p.drawLine(11, 3, 11, 8);
            p.setPen(lavenderFace);
            p.drawLine(12, 4, 16, 4);
            p.drawLine(12, 4, 12, 8);
            p.drawLine(15, 4, 15, 6);
            p.drawLine(16, 4, 16, 6);
            p.setPen(purpleDark);
            p.drawLine(13, 5, 14, 5);
            p.drawLine(13, 6, 13, 8);

            // Wide beveled silver-lavender body on lower-left with 3 horizontal ridges
            p.setPen(black);
            p.setBrush(lavenderFace);
            p.drawRect(2, 9, 11, 8);
            p.setPen(white);
            p.drawLine(3, 10, 12, 10);
            p.drawLine(3, 10, 3, 16);
            p.setPen(purple);
            p.drawLine(12, 10, 12, 16);
            p.drawLine(3, 16, 12, 16);
            p.setPen(black);
            p.drawPoint(4, 11);
            p.setPen(berry);
            p.drawLine(5, 12, 10, 12);
            p.setPen(pinkLight);
            p.drawLine(5, 13, 10, 13);
            p.setPen(plum);
            p.drawLine(5, 14, 10, 14);
        }
    }
    else if (name == QLatin1String("calm"))
    {
        // Serene open-book Calm reading icon in Mac OS 8 Navigator purple/pink palette
        p.setPen(black);
        p.setBrush(purple);
        p.drawRect(2, 6, 16, 10);
        p.setPen(purpleDark);
        p.drawLine(3, 15, 16, 15);
        // Left open page (white with pink highlight and text lines)
        p.setPen(black);
        p.setBrush(white);
        p.drawRect(3, 4, 7, 10);
        p.setPen(pinkLight);
        p.drawLine(4, 5, 9, 5);
        p.setPen(purple);
        p.drawLine(5, 7, 8, 7);
        p.drawLine(5, 9, 8, 9);
        p.drawLine(5, 11, 8, 11);
        // Right open page (soft pink with white highlight and text lines)
        p.setPen(black);
        p.setBrush(pinkSoft);
        p.drawRect(10, 4, 7, 10);
        p.setPen(white);
        p.drawLine(11, 5, 16, 5);
        p.setPen(purple);
        p.drawLine(12, 7, 15, 7);
        p.drawLine(12, 9, 15, 9);
        p.drawLine(12, 11, 15, 11);
        // Center spine shadow & hanging bookmark ribbon
        p.setPen(purpleDark);
        p.drawLine(10, 5, 10, 14);
        p.setPen(black);
        p.setBrush(pinkLight);
        p.drawRect(13, 14, 2, 4);
    }
    else if (name == QLatin1String("private"))
    {
        // Classic Mac OS / Navigator purple incognito detective hat & spectacles
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(QPolygon({QPoint(5, 8), QPoint(6, 3), QPoint(9, 4), QPoint(11, 4), QPoint(14, 3), QPoint(15, 8)}));
        p.setPen(purpleLight);
        p.drawLine(7, 4, 7, 7);
        p.setPen(pinkLight);
        p.drawLine(6, 7, 14, 7);
        p.setPen(black);
        p.setBrush(purpleDark);
        p.drawRect(2, 8, 16, 2);
        p.setPen(purpleLight);
        p.drawLine(3, 8, 16, 8);
        // Spectacles
        p.setPen(black);
        p.setBrush(purpleDark);
        p.drawRect(3, 12, 6, 5);
        p.drawRect(11, 12, 6, 5);
        p.drawLine(9, 13, 11, 13);
        p.setPen(pinkSoft);
        p.drawPoint(4, 13);
        p.drawPoint(5, 13);
        p.drawPoint(12, 13);
        p.drawPoint(13, 13);
    }
    else if (name == QLatin1String("stop"))
    {
        // Classic 3D Navigator purple/lavender vertical traffic signal with glowing red top lens
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawRect(6, 3, 10, 16);

        // Compact 1px visor ears on the sides of each light (not protruding legs)
        p.setPen(black);
        for (int vy : {4, 8, 12}) {
            p.drawLine(4, vy, 4, vy + 1);
            p.drawLine(15, vy, 15, vy + 1);
        }

        // Main traffic light housing (x: 5..14, y: 2..17) with 2x2 lavender/purple dither
        p.setPen(black);
        p.setBrush(lavender);
        p.drawRect(5, 2, 9, 15);
        ditherRect(QRect(6, 3, 7, 13), lavender, purpleMid);
        p.setPen(white);
        p.drawLine(6, 3, 12, 3);
        p.drawLine(6, 3, 6, 15);
        p.setPen(purple);
        p.drawLine(13, 3, 13, 16);
        p.drawLine(6, 16, 13, 16);

        // Subtle horizontal dividers between the three lens compartments
        p.setPen(purpleLight);
        p.drawLine(6, 7, 13, 7);
        p.drawLine(6, 11, 13, 11);

        // Top glowing ruby-red lens (x: 7..12, y: 3..6) with specular glint
        p.setPen(black);
        p.setBrush(red);
        p.drawRect(7, 3, 5, 3);
        p.setPen(redLight);
        p.drawLine(8, 4, 10, 4);
        p.drawPoint(8, 5);
        p.setPen(white);
        p.drawPoint(8, 4);

        // Middle & bottom dark unlit lenses with soft purple highlight
        for (int ly : {8, 12}) {
            p.setPen(black);
            p.setBrush(purpleDark);
            p.drawRect(7, ly, 5, 3);
            p.setPen(purpleLight);
            p.drawPoint(8, ly + 1);
            p.setPen(purpleMid);
            p.drawPoint(9, ly + 1);
        }
    }

    p.end();
    return pm;
}

QPixmap makeMiniIcon(const QString &name, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    if (size != 14)
        p.scale(size / 14.0, size / 14.0);

    const QColor black(QStringLiteral("#000000"));
    const QColor white(QStringLiteral("#ffffff"));
    const QColor teal(QStringLiteral("#2f8f83"));
    const QColor blue(QStringLiteral("#3366aa"));
    const QColor gold(QStringLiteral("#f2c230"));
    const QColor goldLight(QStringLiteral("#fff4aa"));
    const QColor goldDark(QStringLiteral("#996600"));
    const QColor red(QStringLiteral("#cc3333"));
    const QColor purple(QStringLiteral("#685096"));
    const QColor purpleLight(QStringLiteral("#8b72ba"));
    const QColor purpleMid(QStringLiteral("#a98fd6"));
    const QColor purpleDark(QStringLiteral("#3b2a5e"));
    const QColor pinkLight(QStringLiteral("#f4c6e7"));
    const QColor pinkSoft(QStringLiteral("#ffe3f5"));
    const QColor plum(QStringLiteral("#8b3a82"));
    const QColor berry(QStringLiteral("#b84a62"));
    const QColor lavenderFace(QStringLiteral("#d9d0eb"));

    if (name == QLatin1String("bookmarks"))
    {
        p.setPen(black);
        p.setBrush(teal);
        p.drawRect(2, 1, 9, 11);
        p.setBrush(red);
        p.drawPolygon(QPolygon({QPoint(5, 2), QPoint(9, 2), QPoint(9, 10), QPoint(7, 8), QPoint(5, 10)}));
    }
    else if (name == QLatin1String("page"))
    {
        p.setPen(black);
        p.setBrush(white);
        p.drawRect(2, 1, 9, 12);
        p.setPen(blue);
        p.drawLine(4, 4, 9, 4);
        p.drawLine(4, 6, 9, 6);
        p.drawLine(4, 8, 8, 8);
    }
    else if (name == QLatin1String("home"))
    {
        p.setPen(black);
        p.setBrush(blue);
        p.drawPolygon(QPolygon({QPoint(7, 1), QPoint(1, 7), QPoint(13, 7)}));
        p.setBrush(gold);
        p.drawRect(3, 7, 8, 6);
    }
    else if (name == QLatin1String("search"))
    {
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#aaddff")));
        p.drawEllipse(1, 1, 8, 8);
        p.drawLine(8, 8, 12, 12);
    }
    else if (name == QLatin1String("guide"))
    {
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#88ccaa")));
        p.drawEllipse(1, 1, 11, 11);
        p.setBrush(red);
        p.drawPolygon(QPolygon({QPoint(9, 4), QPoint(7, 8), QPoint(5, 6)}));
    }
    else if (name == QLatin1String("folder"))
    {
        p.setPen(black);
        p.setBrush(gold);
        p.drawRect(1, 3, 5, 2);
        p.drawRect(1, 4, 11, 8);
    }
    else if (name == QLatin1String("navigator"))
    {
        // Classic Navigator helm in Netzac purple/lavender/pink ramp
        p.setPen(black);
        p.drawLine(7, 0, 7, 13);
        p.drawLine(0, 7, 13, 7);
        p.drawPoint(2, 2);
        p.drawPoint(11, 2);
        p.drawPoint(2, 11);
        p.drawPoint(11, 11);
        p.setPen(purpleDark);
        p.drawPoint(3, 3);
        p.drawPoint(10, 3);
        p.drawPoint(3, 10);
        p.drawPoint(10, 10);
        p.setPen(black);
        p.setBrush(purple);
        p.drawEllipse(2, 2, 10, 10);
        p.setPen(pinkLight);
        p.drawArc(3, 3, 8, 8, 45 * 16, 150 * 16);
        p.setPen(purpleDark);
        p.drawArc(3, 3, 8, 8, 225 * 16, 150 * 16);
        p.setPen(purpleDark);
        p.setBrush(pinkSoft);
        p.drawEllipse(5, 5, 4, 4);
        p.setPen(white);
        p.drawPoint(7, 7);
    }
    else if (name == QLatin1String("mail"))
    {
        // Beveled Platinum envelope in Netzac purple/pink ramp with plum seal
        p.setPen(black);
        p.setBrush(white);
        p.drawRect(1, 3, 11, 8);
        p.fillRect(2, 7, 10, 4, pinkSoft);
        p.setPen(purpleLight);
        p.drawLine(11, 4, 11, 10);
        p.drawLine(2, 10, 11, 10);
        p.setPen(pinkLight);
        p.drawLine(2, 4, 11, 4);
        p.setPen(purpleMid);
        p.drawLine(2, 10, 5, 7);
        p.drawLine(11, 10, 8, 7);
        p.setPen(purpleDark);
        p.drawLine(2, 4, 6, 8);
        p.drawLine(11, 4, 7, 8);
        p.fillRect(6, 7, 2, 2, plum);
        p.setPen(pinkLight);
        p.drawPoint(6, 7);
    }
    else if (name == QLatin1String("collabra"))
    {
        // Overlapping chat bubbles in Netzac purple/pink ramp
        p.setPen(black);
        p.setBrush(purpleLight);
        p.drawRect(5, 1, 7, 6);
        p.drawPoint(10, 8);
        p.setPen(pinkLight);
        p.drawLine(6, 2, 11, 2);
        p.drawLine(6, 2, 6, 5);
        p.setPen(purpleDark);
        p.drawLine(11, 3, 11, 6);
        p.drawLine(7, 6, 11, 6);

        p.setPen(black);
        p.setBrush(white);
        p.drawRect(1, 4, 8, 6);
        p.fillRect(2, 8, 7, 2, pinkSoft);
        p.drawPoint(3, 11);
        p.drawPoint(2, 12);
        p.setPen(white);
        p.drawPoint(3, 10);
        p.setPen(purple);
        p.drawLine(3, 6, 7, 6);
        p.drawLine(3, 8, 6, 8);
    }
    else if (name == QLatin1String("composer"))
    {
        // Git commit-branch card in Netzac purple/pink ramp
        p.setPen(black);
        p.setBrush(white);
        p.drawRect(1, 1, 11, 11);
        p.fillRect(2, 2, 10, 10, pinkSoft);
        p.fillRect(2, 2, 9, 9, white);
        p.setPen(pinkLight);
        p.drawLine(2, 2, 11, 2);
        p.drawLine(2, 2, 2, 11);
        p.setPen(purpleLight);
        p.drawLine(11, 3, 11, 11);
        p.drawLine(3, 11, 11, 11);
        p.setPen(purpleDark);
        p.drawLine(4, 4, 4, 10);
        p.setPen(purple);
        p.drawLine(5, 7, 9, 5);
        p.drawLine(9, 4, 9, 5);
        p.setPen(purpleDark);
        p.setBrush(pinkLight);
        p.drawRect(3, 3, 2, 2);
        p.setBrush(plum);
        p.drawRect(3, 9, 2, 2);
        p.setBrush(purpleMid);
        p.drawRect(8, 3, 2, 2);
    }
    else if (name == QLatin1String("security_open") || name == QLatin1String("security_locked"))
    {
        const bool locked = (name == QLatin1String("security_locked"));
        if (locked)
        {
            // Closed metallic silver-lavender U-shackle
            p.setPen(black);
            p.drawLine(4, 2, 4, 6);
            p.drawLine(5, 1, 9, 1);
            p.drawLine(10, 2, 10, 6);
            p.setPen(white);
            p.drawLine(5, 2, 5, 5);
            p.drawLine(5, 2, 8, 2);
            p.setPen(lavenderFace);
            p.drawLine(9, 2, 9, 5);
            p.setPen(purpleDark);
            p.drawLine(6, 3, 8, 3);
            p.drawLine(6, 4, 6, 5);
            p.drawLine(8, 4, 8, 5);

            // Gleaming gold beveled body with horizontal ridges & keyhole
            p.setPen(black);
            p.setBrush(gold);
            p.drawRect(2, 6, 9, 6);
            p.setPen(goldLight);
            p.drawLine(3, 7, 10, 7);
            p.drawLine(3, 7, 3, 11);
            p.setPen(goldDark);
            p.drawLine(10, 7, 10, 11);
            p.drawLine(3, 11, 10, 11);
            p.drawLine(4, 8, 9, 8);
            p.drawLine(4, 10, 9, 10);
            p.setPen(goldLight);
            p.drawLine(4, 9, 9, 9);
            p.drawPoint(1, 4);
            p.drawPoint(12, 4);
            p.setPen(black);
            p.drawPoint(6, 9);
            p.drawPoint(7, 9);
        }
        else
        {
            // Shackle swung OPEN to the right (classic Netscape 4.0 style)
            p.setPen(black);
            p.drawLine(7, 2, 7, 6);
            p.drawLine(8, 1, 11, 1);
            p.drawLine(12, 2, 12, 5);
            p.drawPoint(11, 5);
            p.setPen(white);
            p.drawLine(8, 2, 8, 5);
            p.drawLine(9, 2, 11, 2);
            p.setPen(lavenderFace);
            p.drawLine(11, 3, 11, 4);
            p.setPen(purpleDark);
            p.drawLine(9, 3, 10, 3);
            p.drawLine(9, 4, 9, 5);

            // Wide beveled silver-lavender body on lower-left with 3 horizontal ridges
            p.setPen(black);
            p.setBrush(lavenderFace);
            p.drawRect(1, 6, 8, 6);
            p.setPen(white);
            p.drawLine(2, 7, 8, 7);
            p.drawLine(2, 7, 2, 11);
            p.setPen(purple);
            p.drawLine(8, 7, 8, 11);
            p.drawLine(2, 11, 8, 11);
            p.setPen(black);
            p.drawPoint(3, 7);
            p.setPen(berry);
            p.drawLine(3, 8, 7, 8);
            p.setPen(pinkLight);
            p.drawLine(3, 9, 7, 9);
            p.setPen(plum);
            p.drawLine(3, 10, 7, 10);
        }
    }
    else if (name == QLatin1String("terminal"))
    {
        // Platinum terminal window in Netzac purple/pink ramp with crisp >_ prompt
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#221833")));
        p.drawRect(1, 1, 11, 11);
        p.fillRect(2, 2, 10, 2, purple);
        p.setPen(pinkLight);
        p.drawLine(2, 2, 11, 2);
        p.setPen(black);
        p.drawLine(2, 4, 11, 4);
        p.setPen(purpleDark);
        p.drawLine(11, 5, 11, 11);
        p.drawLine(2, 11, 11, 11);
        p.setPen(pinkSoft);
        p.drawPoint(3, 6);
        p.drawPoint(4, 7);
        p.drawPoint(5, 8);
        p.drawPoint(4, 9);
        p.drawPoint(3, 10);
        p.drawLine(7, 10, 9, 10);
    }

    p.end();
    return pm;
}

QPixmap makeAlertIcon(const QString &kind, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);

    const QColor black(QStringLiteral("#000000"));
    const QColor white(QStringLiteral("#ffffff"));
    const QColor gold(QStringLiteral("#f2c230"));
    const QColor goldDark(QStringLiteral("#996600"));
    const QColor goldLight(QStringLiteral("#fff4aa"));
    const QColor purple(QStringLiteral("#685096"));
    const QColor purpleLight(QStringLiteral("#8b72ba"));
    const QColor purpleMidLight(QStringLiteral("#a98fd6"));
    const QColor purpleDark(QStringLiteral("#3b2a5e"));
    const QColor pinkLight(QStringLiteral("#f4c6e7"));
    const QColor pinkSoft(QStringLiteral("#ffe3f5"));
    const QColor plumRibbon(QStringLiteral("#8b3a82"));

    if (kind == QLatin1String("certificate"))
    {
        if (size != 48)
            p.scale(qreal(size) / 48.0, qreal(size) / 48.0);

        // Classic ZacOS 9 / Mac OS 8 vertical dog-eared document paired with a
        // chunky beveled Netscape Navigator purple padlock & gold keyhole.
        // 1. Classic dog-eared document sheet (top-left)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#7e768e")));
        p.drawPolygon(QPolygon({
            QPoint(7, 5),
            QPoint(27, 5),
            QPoint(36, 14),
            QPoint(36, 45),
            QPoint(7, 45),
        }));

        const QPolygon docPoly({
            QPoint(5, 3),
            QPoint(25, 3),
            QPoint(34, 12),
            QPoint(34, 43),
            QPoint(5, 43),
        });
        p.setBrush(white);
        p.drawPolygon(docPoly);
        p.setPen(QColor(QStringLiteral("#ece6f5")));
        p.drawLine(33, 13, 33, 42);
        p.drawLine(6, 42, 33, 42);
        p.setPen(QColor(QStringLiteral("#f6f2fb")));
        p.drawLine(32, 13, 32, 41);
        p.drawLine(6, 41, 32, 41);

        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(docPoly);

        // Folded top-right dog-ear corner
        p.setPen(QColor(QStringLiteral("#b4a6cc")));
        p.drawLine(25, 13, 33, 13);
        const QPolygon foldPoly({QPoint(25, 3), QPoint(34, 12), QPoint(25, 12)});
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#e4daf2")));
        p.drawPolygon(foldPoly);
        p.setPen(pinkSoft);
        p.drawLine(26, 6, 26, 11);
        p.drawLine(26, 11, 31, 11);

        // Purple certificate title banner with small gold emblem
        p.setPen(black);
        p.setBrush(purple);
        p.drawRect(8, 7, 14, 5);
        p.setPen(pinkLight);
        p.drawLine(9, 8, 21, 8);
        p.setPen(purpleDark);
        p.drawLine(9, 11, 21, 11);
        p.setPen(Qt::NoPen);
        p.setBrush(gold);
        p.drawRect(9, 8, 3, 3);
        p.setPen(goldLight);
        p.drawPoint(9, 8);

        // Crisp document text lines
        p.setPen(purple);
        p.drawLine(8, 15, 29, 15);
        p.setPen(purpleLight);
        p.drawLine(8, 18, 25, 18);
        p.drawLine(8, 21, 22, 21);
        p.setPen(QColor(QStringLiteral("#b4a2d4")));
        p.drawLine(8, 24, 21, 24);
        p.drawLine(8, 27, 20, 27);

        // Bottom-left verification stamp box
        p.setPen(purpleLight);
        p.setBrush(pinkSoft);
        p.drawRect(8, 32, 11, 6);
        p.setPen(purple);
        p.drawLine(10, 35, 12, 37);
        p.drawLine(12, 37, 16, 33);

        // 2. Chunky Navigator purple padlock (overlapping lower-right)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#5a4b78")));
        p.drawRect(26, 30, 19, 16);

        // Metallic Platinum shackle arch
        const QPolygon shackle({
            QPoint(27, 28),
            QPoint(27, 22),
            QPoint(30, 18),
            QPoint(37, 18),
            QPoint(40, 22),
            QPoint(40, 28),
            QPoint(37, 28),
            QPoint(37, 23),
            QPoint(35, 21),
            QPoint(32, 21),
            QPoint(30, 23),
            QPoint(30, 28),
        });
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#d8d2e6")));
        p.drawPolygon(shackle);
        p.setPen(white);
        p.drawLine(28, 22, 28, 27);
        p.drawLine(30, 19, 36, 19);
        p.drawPoint(29, 20);
        p.setPen(purpleLight);
        p.drawLine(39, 22, 39, 27);
        p.drawLine(31, 20, 36, 20);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(shackle);

        // Chamfered beveled padlock body
        const QPolygon lockBody({
            QPoint(25, 28),
            QPoint(42, 28),
            QPoint(43, 29),
            QPoint(43, 43),
            QPoint(42, 44),
            QPoint(25, 44),
            QPoint(24, 43),
            QPoint(24, 29),
        });
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(lockBody);
        p.setPen(pinkLight);
        p.drawLine(25, 29, 41, 29);
        p.drawLine(25, 29, 25, 42);
        p.setPen(purpleLight);
        p.drawLine(26, 30, 40, 30);
        p.drawLine(26, 30, 26, 41);
        p.setPen(purpleDark);
        p.drawLine(26, 43, 42, 43);
        p.drawLine(42, 30, 42, 43);

        // Platinum horizontal grip grooves on flanks
        for (int gy : {33, 36, 39})
        {
            p.setPen(purpleDark);
            p.drawLine(26, gy, 29, gy);
            p.drawLine(39, gy, 41, gy);
            p.setPen(purpleLight);
            p.drawLine(26, gy + 1, 29, gy + 1);
            p.drawLine(39, gy + 1, 41, gy + 1);
        }

        // Gold keyhole escutcheon & crisp keyhole
        p.setPen(purpleDark);
        p.setBrush(gold);
        p.drawRect(31, 32, 6, 8);
        p.setPen(goldLight);
        p.drawLine(32, 33, 36, 33);
        p.drawLine(32, 33, 32, 39);
        p.setPen(goldDark);
        p.drawLine(36, 34, 36, 39);
        p.drawLine(32, 39, 36, 39);
        p.setPen(Qt::NoPen);
        p.setBrush(black);
        p.drawRect(33, 34, 3, 2);
        p.drawRect(34, 36, 1, 3);
    }
    else if (kind == QLatin1String("source"))
    {
        if (size != 48)
            p.scale(qreal(size) / 48.0, qreal(size) / 48.0);

        // Classic ZacOS 9 vertical dog-eared document paired with a beveled
        // Netscape Navigator purple code badge ("< / >").
        // 1. Dog-eared document sheet (top-left)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#7e768e")));
        p.drawPolygon(QPolygon({
            QPoint(7, 5),
            QPoint(27, 5),
            QPoint(36, 14),
            QPoint(36, 45),
            QPoint(7, 45),
        }));

        const QPolygon docPoly({
            QPoint(5, 3),
            QPoint(25, 3),
            QPoint(34, 12),
            QPoint(34, 43),
            QPoint(5, 43),
        });
        p.setBrush(white);
        p.drawPolygon(docPoly);
        p.setPen(QColor(QStringLiteral("#ece6f5")));
        p.drawLine(33, 13, 33, 42);
        p.drawLine(6, 42, 33, 42);
        p.setPen(QColor(QStringLiteral("#f6f2fb")));
        p.drawLine(32, 13, 32, 41);
        p.drawLine(6, 41, 32, 41);
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(docPoly);

        // Folded top-right dog-ear corner
        p.setPen(QColor(QStringLiteral("#b4a6cc")));
        p.drawLine(25, 13, 33, 13);
        const QPolygon foldPoly({QPoint(25, 3), QPoint(34, 12), QPoint(25, 12)});
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#e4daf2")));
        p.drawPolygon(foldPoly);
        p.setPen(pinkSoft);
        p.drawLine(26, 6, 26, 11);
        p.drawLine(26, 11, 31, 11);

        // Navigator purple header strip & indented code lines
        p.setPen(black);
        p.setBrush(purple);
        p.drawRect(8, 7, 14, 4);
        p.setPen(pinkLight);
        p.drawLine(9, 8, 21, 8);

        p.setPen(purple);
        p.drawLine(8, 14, 24, 14);
        p.setPen(purpleLight);
        p.drawLine(10, 17, 29, 17);
        p.drawLine(10, 20, 26, 20);
        p.setPen(QColor(QStringLiteral("#b4a2d4")));
        p.drawLine(12, 23, 21, 23);
        p.drawLine(10, 26, 18, 26);
        p.setPen(purpleLight);
        p.drawLine(8, 29, 17, 29);
        p.setPen(purple);
        p.drawLine(8, 32, 17, 32);

        // 2. Beveled Navigator purple code badge (lower-right)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#5a4b78")));
        p.drawRect(21, 25, 25, 21);

        const QPolygon badge({
            QPoint(20, 23),
            QPoint(43, 23),
            QPoint(44, 24),
            QPoint(44, 43),
            QPoint(43, 44),
            QPoint(20, 44),
            QPoint(19, 43),
            QPoint(19, 24),
        });
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(badge);
        p.setPen(pinkLight);
        p.drawLine(20, 24, 42, 24);
        p.drawLine(20, 24, 20, 42);
        p.setPen(purpleLight);
        p.drawLine(21, 25, 41, 25);
        p.drawLine(21, 25, 21, 41);
        p.setPen(purpleDark);
        p.drawLine(21, 43, 43, 43);
        p.drawLine(43, 25, 43, 43);

        // Crisp "< / >" glyph inside the badge
        // Shadow pass
        p.setPen(purpleDark);
        p.drawLine(27, 31, 24, 34);
        p.drawLine(24, 35, 27, 38);
        p.drawLine(34, 30, 30, 39);
        p.drawLine(37, 31, 40, 34);
        p.drawLine(40, 35, 37, 38);

        // "<" and ">" in bright white
        p.setPen(white);
        p.drawLine(26, 30, 23, 33);
        p.drawLine(27, 30, 24, 33);
        p.drawLine(23, 34, 26, 37);
        p.drawLine(24, 34, 27, 37);

        p.drawLine(36, 30, 39, 33);
        p.drawLine(37, 30, 40, 33);
        p.drawLine(39, 34, 36, 37);
        p.drawLine(40, 34, 37, 37);

        // "/" in Navigator gold
        p.setPen(gold);
        p.drawLine(33, 29, 29, 38);
        p.drawLine(34, 29, 30, 38);
        p.setPen(goldLight);
        p.drawPoint(33, 29);
        p.drawPoint(34, 29);
    }
    else if (kind == QLatin1String("theme_zacos9"))
    {
        if (size != 48)
            p.scale(qreal(size) / 48.0, qreal(size) / 48.0);

        // Classic compact all-in-one desktop computer (original ZacOS 9 Platinum tribute)
        // Subtle bottom-right drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#7e768e")));
        p.drawPolygon(QPolygon({
            QPoint(11, 6),
            QPoint(39, 6),
            QPoint(40, 7),
            QPoint(40, 41),
            QPoint(38, 42),
            QPoint(38, 46),
            QPoint(13, 46),
            QPoint(11, 41),
        }));

        // Stepped Platinum pedestal base (x: 11..36, y: 40..44)
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#d8d2e6")));
        p.drawRect(11, 40, 25, 4);
        p.setPen(purple);
        p.drawLine(12, 40, 35, 40);
        p.setPen(white);
        p.drawLine(12, 41, 12, 43);
        p.setPen(purpleLight);
        p.drawLine(15, 42, 32, 42);

        // Tall chamfered Platinum CRT body (x: 9..38, y: 4..39)
        const QPolygon body({
            QPoint(10, 4),
            QPoint(37, 4),
            QPoint(38, 5),
            QPoint(38, 38),
            QPoint(37, 39),
            QPoint(10, 39),
            QPoint(9, 38),
            QPoint(9, 5),
        });
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#e8e4ef")));
        p.drawPolygon(body);

        // Top-left bevel highlights & bottom-right shadow strokes
        p.setPen(white);
        p.drawLine(10, 5, 36, 5);
        p.drawLine(10, 5, 10, 37);
        p.setPen(pinkLight);
        p.drawLine(11, 6, 35, 6);
        p.drawLine(11, 6, 11, 36);
        p.setPen(QColor(QStringLiteral("#b4a6cc")));
        p.drawLine(11, 38, 37, 38);
        p.drawLine(37, 6, 37, 38);
        p.setPen(purpleLight);
        p.drawLine(12, 37, 36, 37);
        p.drawLine(36, 7, 36, 37);

        // Recessed CRT bezel (x: 13..34, y: 8..25)
        p.setPen(purpleDark);
        p.drawLine(13, 8, 34, 8);
        p.drawLine(13, 8, 13, 25);
        p.setPen(white);
        p.drawLine(13, 25, 34, 25);
        p.drawLine(34, 8, 34, 25);

        // Inner CRT screen (x: 14..33, y: 9..24)
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#e4daf2")));
        p.drawRect(14, 9, 19, 15);
        p.setPen(Qt::NoPen);
        p.setBrush(pinkSoft);
        p.drawRect(15, 10, 18, 8);
        // Platinum pinstripe title bar at top of screen
        p.setPen(purple);
        p.drawLine(15, 10, 32, 10);
        p.setPen(purpleMidLight);
        p.drawLine(15, 11, 32, 11);
        // Screen top-left glint
        p.setPen(white);
        p.drawLine(15, 12, 15, 18);

        // Bold pixel-art "Z" centered inside the screen (x: 19..28, y: 13..22)
        // Drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(purpleDark);
        p.drawRect(20, 15, 9, 1);
        p.drawRect(25, 16, 3, 1);
        p.drawRect(24, 17, 3, 1);
        p.drawRect(23, 18, 3, 1);
        p.drawRect(22, 19, 3, 1);
        p.drawRect(21, 20, 3, 1);
        p.drawRect(20, 23, 10, 1);

        // Main purple "Z" body
        p.setBrush(purple);
        p.drawRect(19, 13, 10, 2);
        p.drawRect(25, 15, 3, 1);
        p.drawRect(24, 16, 3, 1);
        p.drawRect(23, 17, 3, 1);
        p.drawRect(22, 18, 3, 1);
        p.drawRect(21, 19, 3, 1);
        p.drawRect(20, 20, 3, 1);
        p.drawRect(19, 21, 10, 2);

        // Top highlights
        p.setPen(pinkLight);
        p.drawLine(19, 13, 28, 13);
        p.setPen(purpleLight);
        p.drawLine(19, 21, 28, 21);

        // Front lower panel: original Netzac purple badge (no Apple logo, no floppy slot)
        p.setPen(black);
        p.setBrush(purple);
        p.drawRect(13, 29, 4, 4);
        p.setPen(gold);
        p.drawPoint(15, 31);

        // Subtle Platinum horizontal decorative trim lines
        p.setPen(QColor(QStringLiteral("#b4a6cc")));
        p.drawLine(20, 30, 34, 30);
        p.drawLine(20, 32, 34, 32);
        p.setPen(white);
        p.drawLine(20, 31, 34, 31);
        p.drawLine(20, 33, 34, 33);
    }
    else if (kind == QLatin1String("theme_system"))
    {
        if (size != 48)
            p.scale(qreal(size) / 48.0, qreal(size) / 48.0);

        // Modern slim-bezel widescreen desktop monitor in Netzac pixel-art style
        // Subtle bottom-right drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#7e768e")));
        p.drawRect(5, 9, 41, 26);
        p.drawRect(22, 35, 7, 7);
        p.drawRect(15, 42, 21, 3);

        // Sleek tapered neck (x: 20..27, y: 33..40) & flat stand base (x: 13..34, y: 40..43)
        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#d8d2e6")));
        p.drawRect(20, 33, 7, 7);
        p.setPen(white);
        p.drawLine(21, 34, 21, 39);
        p.setPen(purple);
        p.drawLine(26, 34, 26, 39);
        p.setPen(purpleDark);
        p.drawLine(21, 34, 26, 34);

        p.setPen(black);
        p.setBrush(QColor(QStringLiteral("#e8e4ef")));
        p.drawRect(13, 40, 21, 3);
        p.setPen(white);
        p.drawLine(14, 41, 33, 41);
        p.setPen(purpleLight);
        p.drawLine(14, 42, 33, 42);

        // Wide slim-bezel monitor frame (x: 3..44, y: 7..33, chamfered corners)
        const QPolygon bezel({
            QPoint(4, 7),
            QPoint(43, 7),
            QPoint(44, 8),
            QPoint(44, 32),
            QPoint(43, 33),
            QPoint(4, 33),
            QPoint(3, 32),
            QPoint(3, 8),
        });
        p.setPen(black);
        p.setBrush(purpleDark);
        p.drawPolygon(bezel);
        p.setPen(purpleLight);
        p.drawLine(4, 8, 42, 8);
        p.drawLine(4, 8, 4, 31);

        // Light-lavender chin strip along y: 30..32 with gold power dot
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#dcd6e8")));
        p.drawRect(4, 30, 40, 3);
        p.setPen(white);
        p.drawLine(4, 30, 43, 30);
        p.setPen(black);
        p.drawLine(4, 33, 43, 33);
        p.setPen(gold);
        p.drawRect(23, 31, 2, 1);

        // Screen interior (x: 6..41, y: 10..29) split into Light (left) & Dark (right)
        p.setPen(black);
        p.setBrush(white);
        p.drawRect(6, 10, 35, 19);

        // Left half: Light modern interface
        p.setPen(Qt::NoPen);
        p.setBrush(pinkSoft);
        p.drawRect(7, 11, 17, 16);
        p.setBrush(QColor(QStringLiteral("#e4daf2")));
        p.drawRect(7, 11, 17, 3);
        // Tiny window dots
        p.setPen(plumRibbon);
        p.drawPoint(9, 12);
        p.setPen(gold);
        p.drawPoint(11, 12);
        p.setPen(purple);
        p.drawPoint(13, 12);
        // Clean UI content bars
        p.setPen(purple);
        p.drawLine(9, 16, 18, 16);
        p.drawLine(9, 17, 18, 17);
        p.setPen(purpleMidLight);
        p.drawLine(9, 20, 21, 20);
        p.drawLine(9, 22, 19, 22);
        p.drawLine(9, 24, 16, 24);

        // Right half: Dark modern interface
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#2b1f44")));
        p.drawRect(24, 11, 17, 16);
        p.setBrush(purpleDark);
        p.drawRect(24, 11, 17, 3);
        // Crescent accent highlight
        p.setPen(gold);
        p.drawPoint(38, 12);
        p.drawPoint(37, 13);
        p.setPen(goldLight);
        p.drawPoint(38, 13);
        // Luminous content bars
        p.setPen(pinkLight);
        p.drawLine(26, 16, 35, 16);
        p.drawLine(26, 17, 35, 17);
        p.setPen(purpleMidLight);
        p.drawLine(26, 20, 38, 20);
        p.drawLine(26, 22, 36, 22);
        p.drawLine(26, 24, 33, 24);

        // Center split hairline
        p.setPen(black);
        p.drawLine(23, 11, 23, 26);

        // Modern bottom taskbar/dock strip bridging both halves (y: 27..28)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#d8d2e6")));
        p.drawRect(7, 27, 17, 2);
        p.setBrush(purple);
        p.drawRect(24, 27, 17, 2);
        p.setPen(purple);
        p.drawPoint(17, 27);
        p.setPen(plumRibbon);
        p.drawPoint(20, 27);
        p.setPen(pinkLight);
        p.drawPoint(25, 27);
        p.setPen(gold);
        p.drawPoint(28, 27);
    }
    else if (kind == QLatin1String("question") || kind == QLatin1String("whatsnew"))
    {
        if (size != 32)
            p.scale(qreal(size) / 32.0, qreal(size) / 32.0);

        // Original talking-figure + speech-bubble homage to classic System 1.0
        // alerts, rendered in Netzac's purple & soft-pink Platinum palette.
        // 1. Shoulders & tunic
        const QPolygon bust({
            QPoint(2, 29),
            QPoint(2, 24),
            QPoint(4, 21),
            QPoint(6, 20),
            QPoint(12, 20),
            QPoint(14, 21),
            QPoint(16, 24),
            QPoint(16, 29),
        });
        p.setPen(black);
        p.setBrush(purple);
        p.drawPolygon(bust);
        p.setPen(pinkLight);
        p.drawLine(4, 22, 6, 21);
        p.drawLine(3, 24, 3, 28);
        p.setPen(purpleLight);
        p.drawLine(4, 23, 5, 22);
        p.drawLine(4, 24, 4, 28);
        p.setPen(purpleDark);
        p.drawLine(15, 24, 15, 28);
        p.drawLine(4, 28, 15, 28);

        // Collar V & neck
        p.setPen(Qt::NoPen);
        p.setBrush(pinkSoft);
        p.drawPolygon(QPolygon({QPoint(7, 20), QPoint(11, 20), QPoint(9, 23)}));
        p.setPen(black);
        p.drawRect(7, 18, 4, 2);

        // 2. Friendly 3/4-view head
        const QPolygon head({
            QPoint(5, 11),
            QPoint(7, 9),
            QPoint(12, 9),
            QPoint(14, 11),
            QPoint(14, 17),
            QPoint(12, 19),
            QPoint(7, 19),
            QPoint(5, 17),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(pinkSoft);
        p.drawPolygon(head);

        // Hair cap & highlight
        p.setBrush(purpleDark);
        p.drawPolygon(QPolygon({
            QPoint(5, 15),
            QPoint(5, 11),
            QPoint(7, 9),
            QPoint(12, 9),
            QPoint(14, 11),
            QPoint(14, 12),
            QPoint(8, 12),
            QPoint(7, 13),
            QPoint(6, 15),
        }));
        p.setPen(purpleLight);
        p.drawLine(7, 10, 11, 10);
        p.drawPoint(6, 11);

        // Cheek highlight & shadow
        p.setPen(white);
        p.drawLine(7, 13, 7, 15);
        p.setPen(pinkLight);
        p.drawLine(7, 18, 12, 18);
        p.drawPoint(13, 16);

        // Eyes, nose & slight smile
        p.setPen(black);
        p.drawLine(9, 13, 9, 14);
        p.drawLine(12, 13, 12, 14);
        p.drawPoint(11, 15);
        p.drawLine(9, 17, 11, 17);

        // Crisp outer head outline
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(head);

        // 3. Chamfered speech bubble with purple "?"
        p.setPen(purpleDark);
        p.drawLine(19, 16, 28, 16);
        p.drawLine(30, 5, 30, 14);
        p.drawPoint(29, 15);

        const QPolygon bubble({
            QPoint(18, 2),
            QPoint(27, 2),
            QPoint(29, 4),
            QPoint(29, 13),
            QPoint(27, 15),
            QPoint(19, 15),
            QPoint(15, 17),
            QPoint(17, 13),
            QPoint(16, 13),
            QPoint(16, 4),
        });
        p.setPen(black);
        p.setBrush(white);
        p.drawPolygon(bubble);
        p.setPen(pinkSoft);
        p.drawLine(19, 14, 27, 14);
        p.drawLine(28, 5, 28, 13);

        if (kind == QLatin1String("whatsnew"))
        {
            // Crisp pixel-art gold star & sparkle inside the speech bubble
            const QPolygon star({
                QPoint(22, 4),
                QPoint(23, 6),
                QPoint(26, 6),
                QPoint(24, 8),
                QPoint(25, 11),
                QPoint(22, 9),
                QPoint(19, 11),
                QPoint(20, 8),
                QPoint(18, 6),
                QPoint(21, 6),
            });
            p.setPen(goldDark);
            p.setBrush(gold);
            p.drawPolygon(star);
            p.setPen(goldLight);
            p.drawPoint(22, 5);
            p.drawLine(19, 6, 21, 6);
            p.drawPoint(21, 7);
            // Tiny purple-plum sparkle at top-right of the bubble
            p.setPen(purple);
            p.drawPoint(26, 4);
            p.setPen(pinkLight);
            p.drawPoint(27, 4);
        }
        else
        {
            // Bold pixel "?"
            p.setPen(Qt::NoPen);
            p.setBrush(purple);
            p.drawRect(20, 4, 5, 2);
            p.drawRect(19, 5, 2, 2);
            p.drawRect(24, 5, 2, 3);
            p.drawRect(22, 8, 3, 1);
            p.drawRect(22, 9, 2, 2);
            p.drawRect(22, 12, 2, 2);
            p.setPen(purpleLight);
            p.drawLine(21, 4, 23, 4);
            p.setPen(purpleDark);
            p.drawLine(25, 6, 25, 7);
            p.drawPoint(23, 10);
            p.drawPoint(23, 13);
        }
    }
    else
    {
        // Both "warning" and "info" (default) use classic Mac OS 8 Platinum 3D beveled triangles
        // with a centered tapered "!" on a 32x32 pixel-art grid.
        if (size != 32)
            p.scale(qreal(size) / 32.0, qreal(size) / 32.0);

        const bool isWarning = (kind == QLatin1String("warning"));
        const QColor rimColor = isWarning ? gold : purple;
        const QColor hiBright = isWarning ? goldLight : pinkSoft;
        const QColor hiMid = isWarning ? QColor(QStringLiteral("#ffe066")) : pinkLight;
        const QColor shDark = isWarning ? goldDark : purpleDark;
        const QColor shMid = isWarning ? QColor(QStringLiteral("#cc9918")) : QColor(QStringLiteral("#4e3a78"));
        const QColor faceColor = isWarning ? QColor(QStringLiteral("#ffcc00")) : purpleLight;
        const QColor faceSheen = isWarning ? QColor(QStringLiteral("#ffe666")) : purpleMidLight;
        const QColor faceShade = isWarning ? gold : purple;

        // Subtle bottom-right drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#7e768e")));
        p.drawPolygon(QPolygon({
            QPoint(17, 5),
            QPoint(18, 5),
            QPoint(31, 27),
            QPoint(31, 29),
            QPoint(29, 30),
            QPoint(6, 30),
            QPoint(5, 29),
        }));

        // Symmetric chamfered outer triangle (center axis x = 15..16)
        const QPolygon outerTri({
            QPoint(15, 2),
            QPoint(16, 2),
            QPoint(18, 4),
            QPoint(29, 25),
            QPoint(29, 27),
            QPoint(27, 28),
            QPoint(4, 28),
            QPoint(2, 27),
            QPoint(2, 25),
            QPoint(13, 4),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(rimColor);
        p.drawPolygon(outerTri);

        // 3D Platinum bevel rims: bright top-left highlight & deep bottom-right shadow
        p.setPen(hiBright);
        p.drawLine(15, 3, 14, 4);
        p.drawLine(13, 5, 3, 25);
        p.drawLine(3, 25, 3, 26);
        p.setPen(hiMid);
        p.drawLine(15, 4, 4, 25);
        p.drawLine(4, 26, 5, 26);

        p.setPen(shDark);
        p.drawLine(17, 4, 28, 25);
        p.drawLine(28, 25, 28, 26);
        p.drawLine(4, 27, 27, 27);
        p.setPen(shMid);
        p.drawLine(16, 5, 27, 25);
        p.drawLine(5, 26, 26, 26);

        // Inner triangle face + subtle inner bevel sheen
        const QPolygon innerTri({
            QPoint(15, 5),
            QPoint(16, 5),
            QPoint(26, 25),
            QPoint(5, 25),
        });
        p.setPen(Qt::NoPen);
        p.setBrush(faceColor);
        p.drawPolygon(innerTri);
        p.setPen(faceSheen);
        p.drawLine(15, 6, 6, 24);
        p.setPen(faceShade);
        p.drawLine(7, 24, 25, 24);

        // Crisp 1px black outer silhouette
        p.setPen(black);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(outerTri);

        // Classic Mac OS 8 tapered exclamation mark ("!") centered on x = 14..17
        p.setPen(Qt::NoPen);
        if (isWarning)
        {
            // Emboss highlight shifted (+1, +1) beneath dark "!"
            p.setBrush(goldLight);
            p.drawRect(16, 10, 2, 9);
            p.drawRect(15, 11, 4, 5);
            p.drawRect(16, 21, 2, 4);
            p.drawRect(15, 22, 4, 2);

            // Crisp black tapered "!"
            p.setBrush(black);
            p.drawRect(15, 9, 2, 9);
            p.drawRect(14, 10, 4, 5);
            p.drawRect(15, 20, 2, 4);
            p.drawRect(14, 21, 4, 2);

            // Subtle top-left specular pixel
            p.setPen(QColor(QStringLiteral("#444444")));
            p.drawPoint(15, 10);
            p.drawPoint(15, 21);
        }
        else
        {
            // Dark 1px outline around white "!" so it pops sharply on lavender Platinum
            p.setBrush(purpleDark);
            p.drawRect(13, 10, 6, 4);
            p.drawRect(14, 9, 4, 8);
            p.drawRect(15, 8, 2, 10);
            p.drawRect(14, 19, 4, 4);
            p.drawRect(13, 20, 6, 2);

            // Luminous white tapered "!"
            p.setBrush(white);
            p.drawRect(14, 10, 4, 4);
            p.drawRect(15, 9, 2, 8);
            p.drawRect(14, 20, 4, 2);

            // Subtle Platinum pinkSoft tint on bottom-right edge of white "!"
            p.setPen(pinkSoft);
            p.drawLine(17, 11, 17, 13);
            p.drawPoint(16, 16);
            p.drawLine(15, 21, 17, 21);
        }
    }

    p.end();
    return pm;
}

void drawPlatinumBevelButton(
    QPainter &painter,
    const QRect &rect,
    const QPalette &palette,
    bool enabled,
    bool down,
    bool hovered,
    const QWidget *widget)
{
    const bool usePlatinumBevel =
        (s_activeTheme == NetzacPreferences::UiTheme::Zacos9 || s_activeTheme == NetzacPreferences::UiTheme::Platinum);
    if (!usePlatinumBevel)
    {
        QStyle *st = widget ? widget->style() : QApplication::style();
        if (!st)
            return;
        QStyleOptionButton opt;
        if (widget)
            opt.initFrom(widget);
        opt.rect = rect;
        opt.palette = palette;
        opt.features = QStyleOptionButton::None;
        opt.state = QStyle::State_None;
        if (enabled)
            opt.state |= QStyle::State_Enabled;
        if (down)
            opt.state |= QStyle::State_Sunken;
        else
            opt.state |= QStyle::State_Raised;
        if (hovered && enabled)
            opt.state |= QStyle::State_MouseOver;
        painter.save();
        st->drawPrimitive(QStyle::PE_PanelButtonCommand, &opt, &painter, widget);
        painter.restore();
        return;
    }

    const int x1 = rect.left();
    const int y1 = rect.top();
    const int x2 = rect.right();
    const int y2 = rect.bottom();
    if (x2 - x1 < 4 || y2 - y1 < 4)
        return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const QColor win = palette.color(QPalette::Window);
    const QColor btn = palette.color(QPalette::Button);
    const QColor light = palette.color(QPalette::Light);
    const QColor dark = palette.color(QPalette::Dark);
    const bool isDark = btn.lightness() < 128;

    if (!enabled)
    {
        painter.fillRect(rect, win);
        painter.setPen(blendColor(win, dark, 0.60));
        painter.drawRect(x1, y1, x2 - x1, y2 - y1);
        painter.restore();
        return;
    }

    QColor fill, outerTl, outerBr, outerMix, innerTl, innerBr, innerMix;
    if (down)
    {
        if (isDark)
        {
            fill = btn.darker(140);
            outerTl = btn.darker(220);
            outerBr = btn.lighter(120);
            outerMix = btn.darker(150);
            innerTl = btn.darker(170);
            innerBr = btn.lighter(110);
            innerMix = fill;
        }
        else
        {
            fill = dark;
            outerTl = dark.darker(400);
            outerBr = dark.darker(133);
            outerMix = dark.darker(160);
            innerTl = dark.darker(160);
            innerBr = blendColor(dark, light, 0.28);
            innerMix = fill;
        }
    }
    else
    {
        if (isDark)
        {
            fill = hovered ? btn.lighter(112) : btn;
            outerTl = btn.lighter(135);
            outerBr = btn.darker(190);
            outerMix = btn.darker(120);
            innerTl = light;
            innerBr = btn.darker(145);
            innerMix = btn;
        }
        else
        {
            const QColor face = (btn == win) ? btn.darker(108) : btn;
            fill = hovered ? face.lighter(106) : face;
            outerTl = dark;
            outerBr = dark.darker(200);
            outerMix = blendColor(outerTl, outerBr, 0.25);
            innerTl = light;
            innerBr = blendColor(face, dark, 0.75);
            innerMix = face;
        }
    }

    painter.fillRect(QRect(x1 + 2, y1 + 2, x2 - x1 - 3, y2 - y1 - 3), fill);

    painter.setPen(outerTl);
    painter.drawLine(x1, y1, x2 - 1, y1);
    painter.drawLine(x1, y1, x1, y2 - 1);
    painter.setPen(outerBr);
    painter.drawLine(x1 + 1, y2, x2, y2);
    painter.drawLine(x2, y1 + 1, x2, y2);
    painter.setPen(outerMix);
    painter.drawPoint(x2, y1);
    painter.drawPoint(x1, y2);

    painter.setPen(innerTl);
    painter.drawLine(x1 + 1, y1 + 1, x2 - 2, y1 + 1);
    painter.drawLine(x1 + 1, y1 + 1, x1 + 1, y2 - 2);
    painter.setPen(innerBr);
    painter.drawLine(x1 + 2, y2 - 1, x2 - 1, y2 - 1);
    painter.drawLine(x2 - 1, y1 + 2, x2 - 1, y2 - 1);
    painter.setPen(innerMix);
    painter.drawPoint(x2 - 1, y1 + 1);
    painter.drawPoint(x1 + 1, y2 - 1);

    painter.restore();
}

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_WAYLAND_CLIENT) && QT_CONFIG(wayland)
namespace
{

    const wl_interface *kPlatinumShellTypes[] = {
        &wl_surface_interface,
        nullptr,
        nullptr,
    };

    const wl_message kPlatinumShellRequests[3] = {
        {"set_window_style", "ou", kPlatinumShellTypes},
        {"set_window_position", "oii", kPlatinumShellTypes},
        {"destroy", "", nullptr},
    };

    const wl_message kPlatinumShellEvents[1] = {
        {"window_position", "oii", kPlatinumShellTypes},
    };

    const wl_interface kPlatinumShellInterface = {
        "platinum_shell_v1",
        1,
        3,
        kPlatinumShellRequests,
        1,
        kPlatinumShellEvents,
    };

    wl_display *s_wlDisplay = nullptr;
    wl_proxy *s_platinumShell = nullptr;
    uint32_t s_platinumShellName = 0;
    bool s_platinumShellInit = false;

    void onWindowPosition(void *, wl_proxy *, wl_surface *, int32_t, int32_t) {}

    using WaylandListenerFn = void (*)(void);
    WaylandListenerFn kPlatinumShellListeners[] = {
        reinterpret_cast<WaylandListenerFn>(&onWindowPosition),
    };

    void onRegistryGlobal(
        void *,
        wl_registry *registry,
        uint32_t name,
        const char *interface,
        uint32_t version)
    {
        if (interface && std::strcmp(interface, kPlatinumShellInterface.name) == 0 && !s_platinumShell)
        {
            const uint32_t bindVersion = version < 1u ? version : 1u;
            if (bindVersion == 0)
                return;
            s_platinumShell = static_cast<wl_proxy *>(
                wl_registry_bind(registry, name, &kPlatinumShellInterface, bindVersion));
            s_platinumShellName = name;
            if (s_platinumShell)
                wl_proxy_add_listener(s_platinumShell, kPlatinumShellListeners, nullptr);
        }
    }

    void onRegistryGlobalRemove(void *, wl_registry *, uint32_t name)
    {
        if (s_platinumShell && name == s_platinumShellName)
        {
            wl_proxy_destroy(s_platinumShell);
            s_platinumShell = nullptr;
            s_platinumShellName = 0;
        }
    }

    const wl_registry_listener kRegistryListener = {
        onRegistryGlobal,
        onRegistryGlobalRemove,
    };

    void ensurePlatinumShell()
    {
        if (s_platinumShellInit)
            return;
        auto *waylandApp = qGuiApp
                               ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()
                               : nullptr;
        if (!waylandApp)
            return;
        wl_display *dpy = waylandApp->display();
        if (!dpy)
            return;
        s_platinumShellInit = true;
        s_wlDisplay = dpy;
        if (wl_registry *registry = wl_display_get_registry(dpy))
        {
            wl_registry_add_listener(registry, &kRegistryListener, nullptr);
            wl_display_roundtrip(dpy);
        }
    }

} // namespace

void setPlatinumWindowPosition(QWidget *window, const QPoint &frameTopLeft)
{
    if (!window || !window->windowHandle())
        return;
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;
    ensurePlatinumShell();
    if (!s_wlDisplay || !s_platinumShell)
        return;

    wl_surface *surface = nullptr;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    surface = reinterpret_cast<wl_surface *>(window->windowHandle()->winId());
#elif __has_include(<qpa/qplatformnativeinterface.h>)
    if (auto *native = QGuiApplication::platformNativeInterface())
    {
        surface = static_cast<wl_surface *>(
            native->nativeResourceForWindow("surface", window->windowHandle()));
    }
#else
    Q_UNUSED(frameTopLeft);
#endif
    if (!surface)
        return;

    wl_proxy_marshal_flags(
        s_platinumShell,
        1,
        nullptr,
        wl_proxy_get_version(s_platinumShell),
        0,
        surface,
        static_cast<int32_t>(frameTopLeft.x()),
        static_cast<int32_t>(frameTopLeft.y()));
    wl_display_flush(s_wlDisplay);
}
#else
void setPlatinumWindowPosition(QWidget *, const QPoint &) {}
#endif

#if defined(Q_OS_LINUX) && defined(ZACOS9_HAVE_QT_DBUS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
namespace
{

    struct WaylandAppMenuEntry
    {
        quint32 winId = 0;
        QString objectPath;
    };

    QHash<const QWidget *, WaylandAppMenuEntry> s_waylandAppMenus;
    quint32 s_nextAppMenuWinId = 1;
    quint32 s_maxSeenMenuBarId = 0;

    void sendAppMenuRegistrarCall(
        const QDBusConnection &bus,
        const QString &method,
        quint32 winId,
        const QString &objectPath = QString())
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("com.canonical.AppMenu.Registrar"),
            QStringLiteral("/com/canonical/AppMenu/Registrar"),
            QStringLiteral("com.canonical.AppMenu.Registrar"),
            method);
        msg << winId;
        if (!objectPath.isEmpty())
            msg << QDBusObjectPath(objectPath);
        bus.send(msg);
    }

} // namespace

void registerWaylandAppMenu(QWidget *window)
{
    if (!window || !QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;

    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    const QDBusConnectionInterface *iface = bus.interface();
    if (!iface || !iface->isServiceRegistered(QStringLiteral("com.canonical.AppMenu.Registrar")))
        return;

    for (auto it = s_waylandAppMenus.begin(); it != s_waylandAppMenus.end();)
    {
        if (!bus.objectRegisteredAt(it.value().objectPath))
            it = s_waylandAppMenus.erase(it);
        else
            ++it;
    }

    if (const auto it = s_waylandAppMenus.constFind(window); it != s_waylandAppMenus.cend())
    {
        sendAppMenuRegistrarCall(
            bus,
            QStringLiteral("RegisterWindow"),
            it.value().winId,
            it.value().objectPath);
        return;
    }

    const quint32 limit = qMin<quint32>(1024, qMax<quint32>(s_maxSeenMenuBarId + 32, 64));
    QString foundPath;
    for (quint32 i = 1; i <= limit; ++i)
    {
        const QString candidate = QStringLiteral("/MenuBar/%1").arg(i);
        if (!bus.objectRegisteredAt(candidate))
            continue;
        s_maxSeenMenuBarId = qMax(s_maxSeenMenuBarId, i);
        bool claimed = false;
        for (const WaylandAppMenuEntry &entry : std::as_const(s_waylandAppMenus))
        {
            if (entry.objectPath == candidate)
            {
                claimed = true;
                break;
            }
        }
        if (!claimed)
            foundPath = candidate;
    }
    if (foundPath.isEmpty())
        return;

    const quint32 winId = s_nextAppMenuWinId++;
    s_waylandAppMenus.insert(window, WaylandAppMenuEntry{winId, foundPath});
    sendAppMenuRegistrarCall(bus, QStringLiteral("RegisterWindow"), winId, foundPath);
}

void unregisterWaylandAppMenu(QWidget *window)
{
    if (!window)
        return;
    const auto it = s_waylandAppMenus.find(window);
    if (it == s_waylandAppMenus.end())
        return;
    const quint32 winId = it.value().winId;
    s_waylandAppMenus.erase(it);

    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    sendAppMenuRegistrarCall(bus, QStringLiteral("UnregisterWindow"), winId);
}
#else
void registerWaylandAppMenu(QWidget *) {}
void unregisterWaylandAppMenu(QWidget *) {}
#endif
