#pragma once

#include "preferences.h"

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QRect>
#include <QString>

class QApplication;
class QPoint;
class QWidget;

struct PlatinumColors {
    QColor window;
    QColor button;
    QColor light;
    QColor midlight;
    QColor mid;
    QColor dark;
    QColor shadow;
    QColor text;
    QColor base;
    QColor highlight;
    QColor disabled;
};

void setUiFontMode(NetzacPreferences::UiFontMode mode);
NetzacPreferences::UiFontMode activeUiFontMode();
QFont zacosFont(const QString &preferred, int pixelSize, bool bold = false);
QFont zacosMonoFont(int pixelSize = 12);
bool hasZacos9Style();
void applyZacos9Theme(
    QApplication &app,
    NetzacPreferences::UiTheme theme = NetzacPreferences::UiTheme::Platinum);
NetzacPreferences::UiTheme activeUiTheme();
QPalette makePrivateWindowPalette(const QPalette &basePalette);
PlatinumColors platinumColors(const QPalette &palette);

QPixmap makeDisabledPixmap(const QPixmap &pm);
QPixmap makeNavIcon(const QString &name, int size = 20);
QPixmap makeMiniIcon(const QString &name, int size = 14);
QPixmap makeAlertIcon(const QString &kind = QStringLiteral("info"), int size = 32);

void drawPlatinumBevelButton(
    QPainter &painter,
    const QRect &rect,
    const QPalette &palette,
    bool enabled,
    bool down,
    bool hovered,
    const QWidget *widget = nullptr);

void setPlatinumWindowPosition(QWidget *window, const QPoint &frameTopLeft);
void registerWaylandAppMenu(QWidget *window);
void unregisterWaylandAppMenu(QWidget *window);
