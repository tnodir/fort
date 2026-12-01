#include "tooltipwidget.h"

#include <QEvent>
#include <QStyleOptionFrame>
#include <QStylePainter>
#include <QToolTip>

namespace {

// The start of [start, start + length) moved inside [boundsStart, boundsEnd), else to boundsStart
int boundedStart(int start, int length, int boundsStart, int boundsEnd)
{
    return qMax(boundsStart, qMin(start, boundsEnd - length));
}

// Next to the anchor on the edge, centered along it
QRect edgeRect(const QRect &anchor, const QSize &size, Qt::Edge edge)
{
    const QPoint center = anchor.center();
    const int x = center.x() - size.width() / 2;
    const int y = center.y() - size.height() / 2;

    switch (edge) {
    case Qt::TopEdge:
        return QRect(QPoint(x, anchor.top() - size.height()), size);
    case Qt::BottomEdge:
        return QRect(QPoint(x, anchor.bottom() + 1), size);
    case Qt::LeftEdge:
        return QRect(QPoint(anchor.left() - size.width(), y), size);
    case Qt::RightEdge:
        return QRect(QPoint(anchor.right() + 1, y), size);
    default:
        Q_UNREACHABLE();
        return {};
    }
}

}

ToolTipWidget::ToolTipWidget(QWidget *parent) : QWidget(parent)
{
    setupLook();

    setAttribute(Qt::WA_ShowWithoutActivating);
}

QRect ToolTipWidget::boundedRect(const QRect &rect, const QRect &bounds)
{
    const int x = boundedStart(rect.x(), rect.width(), bounds.x(), bounds.x() + bounds.width());
    const int y = boundedStart(rect.y(), rect.height(), bounds.y(), bounds.y() + bounds.height());

    return QRect(QPoint(x, y), rect.size());
}

QRect ToolTipWidget::popupRect(
        const QRect &anchor, const QSize &size, const QList<Qt::Edge> &edges, const QRect &bounds)
{
    for (const Qt::Edge edge : edges) {
        const QRect rect = boundedRect(edgeRect(anchor, size, edge), bounds);
        if (!rect.intersects(anchor))
            return rect;
    }

    return boundedRect(edgeRect(anchor, size, edges.first()), bounds);
}

bool ToolTipWidget::event(QEvent *event)
{
    // The event is posted to a window: QToolTip's palette is already updated
    const QEvent::Type type = event->type();
    if (type == QEvent::ApplicationPaletteChange || type == QEvent::ApplicationFontChange) {
        setupLook();
    }

    return QWidget::event(event);
}

void ToolTipWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QStylePainter p(this);
    QStyleOptionFrame opt;
    opt.initFrom(this);
    p.drawPrimitive(QStyle::PE_PanelTipLabel, opt);
}

void ToolTipWidget::setupLook()
{
    QPalette palette = QToolTip::palette();
    const QColor textColor = palette.color(QPalette::ToolTipText);
    palette.setColor(QPalette::WindowText, textColor);

    // The dimmed rows
    QColor disabledTextColor = textColor;
    disabledTextColor.setAlphaF(0.5);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabledTextColor);

    setPalette(palette);
    setFont(QToolTip::font());
}
