#include "guiutil.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPalette>
#include <QPixmap>

namespace {

struct PaletteColor
{
    QPalette::ColorRole role;
    QRgb color;
};

// All the roles: a missing one is of the system's light theme
inline constexpr PaletteColor darkPaletteColors[] = {
    { QPalette::Window, qRgb(53, 53, 53) },
    { QPalette::WindowText, qRgb(224, 224, 224) },
    { QPalette::Base, qRgb(36, 36, 36) },
    { QPalette::AlternateBase, qRgb(45, 45, 45) },
    { QPalette::ToolTipBase, qRgb(36, 36, 36) },
    { QPalette::ToolTipText, qRgb(224, 224, 224) },
    { QPalette::PlaceholderText, qRgb(140, 140, 140) },
    { QPalette::Text, qRgb(224, 224, 224) },
    { QPalette::Button, qRgb(53, 53, 53) },
    { QPalette::ButtonText, qRgb(224, 224, 224) },
    { QPalette::BrightText, qRgb(255, 255, 255) },
    { QPalette::Light, qRgb(90, 90, 90) },
    { QPalette::Midlight, qRgb(70, 70, 70) },
    { QPalette::Mid, qRgb(44, 44, 44) },
    { QPalette::Dark, qRgb(30, 30, 30) },
    { QPalette::Shadow, qRgb(0, 0, 0) },
    { QPalette::Highlight, qRgb(42, 130, 218) },
    { QPalette::HighlightedText, qRgb(255, 255, 255) },
    { QPalette::Link, qRgb(86, 163, 255) },
    { QPalette::LinkVisited, qRgb(180, 140, 255) },
};

inline constexpr PaletteColor darkPaletteDisabledColors[] = {
    { QPalette::WindowText, qRgb(127, 127, 127) },
    { QPalette::Base, qRgb(53, 53, 53) },
    { QPalette::Text, qRgb(127, 127, 127) },
    { QPalette::ButtonText, qRgb(127, 127, 127) },
    { QPalette::Highlight, qRgb(80, 80, 80) },
    { QPalette::HighlightedText, qRgb(160, 160, 160) },
};

}

void GuiUtil::setClipboardData(const QVariant &data)
{
    QClipboard *clipboard = QGuiApplication::clipboard();

    switch (data.userType()) {
    case QMetaType::QPixmap:
        clipboard->setPixmap(data.value<QPixmap>());
        break;
    case QMetaType::QImage:
        clipboard->setImage(data.value<QImage>());
        break;
    default:
        clipboard->setText(data.toString());
    }
}

QString GuiUtil::getClipboardText()
{
    return QGuiApplication::clipboard()->text();
}

QFont GuiUtil::fontBold(QFont::Weight weight)
{
    QFont font;
    font.setWeight(weight);
    return font;
}

QFont GuiUtil::fontItalic()
{
    QFont font;
    font.setItalic(true);
    return font;
}

QFont GuiUtil::fontStrikeOut()
{
    QFont font;
    font.setStrikeOut(true);
    return font;
}

bool GuiUtil::isSameFont(const QFont &f1, const QFont &f2)
{
    return f1.family() == f2.family() && f1.pointSize() == f2.pointSize();
}

QPoint GuiUtil::globalPos(const QMouseEvent *event)
{
    return event->globalPosition().toPoint();
}

QColor GuiUtil::redTextColor(const QPalette &palette)
{
    const bool isDark = palette.color(QPalette::WindowText).lightness() > 127;

    return isDark ? QColor(255, 138, 128) : QColor(211, 47, 47);
}

QPalette GuiUtil::darkPalette()
{
    QPalette palette;

    for (const auto &c : darkPaletteColors) {
        palette.setColor(c.role, QColor(c.color));
    }

    for (const auto &c : darkPaletteDisabledColors) {
        palette.setColor(QPalette::Disabled, c.role, QColor(c.color));
    }

    return palette;
}
