#ifndef GUIUTIL_H
#define GUIUTIL_H

#include <QColor>
#include <QFont>
#include <QVariant>

QT_FORWARD_DECLARE_CLASS(QMouseEvent)
QT_FORWARD_DECLARE_CLASS(QPalette)

class GuiUtil
{
public:
    static void setClipboardData(const QVariant &data);
    static QString getClipboardText();

    static QFont fontBold(QFont::Weight weight = QFont::Bold);
    static QFont fontItalic();
    static QFont fontStrikeOut();
    static bool isSameFont(const QFont &f1, const QFont &f2);

    static QPoint globalPos(const QMouseEvent *event);

    // Readable on the palette's background
    static QColor redTextColor(const QPalette &palette);

    /* For the Fusion style on a Qt, which can't set the color scheme */
    static QPalette darkPalette();
};

#endif // GUIUTIL_H
