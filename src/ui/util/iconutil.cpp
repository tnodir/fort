#include "iconutil.h"

#include <QPainter>
#include <QPen>
#include <QPixmap>

#include "iconcache.h"

QIcon IconUtil::overlayIcon(
        const QString &basePath, const QString &overlayPath, Qt::Alignment alignment)
{
    if (overlayPath.isEmpty()) {
        return IconCache::icon(basePath);
    }

    const auto key = QString("%1|%2|%3").arg(basePath, overlayPath, QString::number(alignment, 16));

    QIcon icon;
    if (IconCache::find(key, icon))
        return icon;

    constexpr int xOffset = 2;
    constexpr int yOffset = 3;

    constexpr int baseWidth = 32;
    constexpr int overlayWidth = 23;
    constexpr int deltaWidth = baseWidth - overlayWidth;

    QPixmap pixmap = IconCache::pixmap(basePath, baseWidth);

    const int dx = (alignment & Qt::AlignRight) ? deltaWidth + xOffset : -xOffset;
    const int dy = (alignment & Qt::AlignBottom) ? deltaWidth + yOffset : -yOffset;

    const QRect rect = QRect(dx, dy, overlayWidth, overlayWidth);

    // Paint the overlay
    {
        const QPixmap overlay = IconCache::pixmap(overlayPath, overlayWidth);
        QPainter p(&pixmap);
        p.drawPixmap(rect, overlay);
    }

    icon = QIcon(pixmap);

    IconCache::insert(key, icon);

    return icon;
}

QIcon IconUtil::progressIcon(const QString &basePath, int percent, const QColor &color)
{
    constexpr int width = 32;
    constexpr int baseWidth = 20;
    constexpr int penWidth = 3;

    QPixmap pixmap(width, width);
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);

    // Paint the base
    {
        constexpr int offset = (width - baseWidth) / 2;

        const QPixmap base = IconCache::pixmap(basePath, baseWidth);
        p.drawPixmap(QRect(offset, offset, baseWidth, baseWidth), base);
    }

    // Paint the arc
    {
        constexpr qreal margin = penWidth / 2.0;

        const QRectF rect = QRectF(0, 0, width, width).adjusted(margin, margin, -margin, -margin);

        p.setPen(QPen(color, penWidth, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(rect, 90 * 16, -percent * 360 * 16 / 100);
    }

    p.end();

    return QIcon(pixmap);
}

QIcon IconUtil::checkableIcon(const QString &iconPath, const QString &checkedIconPath)
{
    // A button or menu draws the icon's On state, when it's checked
    QIcon icon = IconCache::icon(iconPath);
    IconCache::addFile(icon, checkedIconPath, QIcon::Normal, QIcon::On);
    return icon;
}

QIcon IconUtil::grayUncheckedIcon(const QString &iconPath, const QSize &size)
{
    // A disabled button shows its checked state too: in colors when checked, grayed when not
    const QPixmap grayPixmap = IconCache::icon(iconPath).pixmap(size, QIcon::Disabled);

    QIcon icon;
    icon.addPixmap(grayPixmap, QIcon::Normal, QIcon::Off);
    icon.addPixmap(grayPixmap, QIcon::Disabled, QIcon::Off);
    IconCache::addFile(icon, iconPath, QIcon::Normal, QIcon::On);
    IconCache::addFile(icon, iconPath, QIcon::Disabled, QIcon::On);
    return icon;
}

QIcon IconUtil::clearIcon()
{
    return IconCache::icon(":/icons/clear.png");
}

QIcon IconUtil::closeIcon()
{
    return IconCache::icon(":/icons/close.png");
}

QIcon IconUtil::filterIcon(bool filtered)
{
    constexpr auto iconPath = ":/icons/table_tab_search.png";

    return filtered ? overlayIcon(iconPath, ":/icons/tick.png") : IconCache::icon(iconPath);
}
