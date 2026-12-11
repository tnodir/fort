#ifndef ICONUTIL_H
#define ICONUTIL_H

#include <QIcon>

QT_FORWARD_DECLARE_CLASS(QColor)

class IconUtil
{
public:
    static QIcon overlayIcon(const QString &basePath, const QString &overlayPath,
            Qt::Alignment alignment = Qt::AlignRight | Qt::AlignBottom);

    /* The base icon inside the progress arc, clockwise from 12 o'clock */
    static QIcon progressIcon(const QString &basePath, int percent, const QColor &color);

    static QIcon checkableIcon(const QString &iconPath, const QString &checkedIconPath);
    static QIcon grayUncheckedIcon(const QString &iconPath, const QSize &size);

    // As the line edits' Clear button
    static QIcon clearIcon();

    static QIcon closeIcon();

    // The Filters button's icon, ticked when a filter is set
    static QIcon filterIcon(bool filtered);
};

#endif // ICONUTIL_H
