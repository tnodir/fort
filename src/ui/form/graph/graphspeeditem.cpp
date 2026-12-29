#include "graphspeeditem.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPen>

#include <util/iconcache.h>

namespace {

inline constexpr int speedBgAlpha = 130;
inline constexpr int speedArrowSpacing = 2;
inline constexpr int flagExtentMin = 16; // the icon's size
inline constexpr int flagExtentMax = 32;
inline constexpr char speedSampleText[] = "8888 MiB/s"; // the widest speed text by default
inline constexpr double speedArrowTop = 0.18; // of the text's height
inline constexpr double speedArrowWidth = 0.55; // of the text's height
inline constexpr double speedArrowHeight = 0.66; // of the text's height
inline constexpr double speedArrowShaft = 0.36; // of the arrow's width
inline constexpr double speedArrowHead = 0.45; // of the arrow's height

QPainterPath arrowPath(const QRectF &rect, bool down)
{
    const qreal shaftHalf = rect.width() * speedArrowShaft / 2;
    const qreal headHeight = rect.height() * speedArrowHead;
    const qreal centerX = rect.center().x();

    // From the shaft's end to the head's tip
    const qreal endY = down ? rect.top() : rect.bottom();
    const qreal tipY = down ? rect.bottom() : rect.top();
    const qreal headY = down ? (tipY - headHeight) : (tipY + headHeight);

    const QPolygonF polygon = {
        { centerX - shaftHalf, endY },
        { centerX + shaftHalf, endY },
        { centerX + shaftHalf, headY },
        { rect.right(), headY },
        { centerX, tipY },
        { rect.left(), headY },
        { centerX - shaftHalf, headY },
    };

    QPainterPath path;
    path.addPolygon(polygon);
    path.closeSubpath();

    return path;
}

qreal layoutSpeedItem(QGraphicsItem *item, qreal x)
{
    item->setPos(x, 0);

    // The items' rectangles start at 0
    return x + item->boundingRect().right();
}

void layoutSpeedRow(QGraphicsItem *arrow, QGraphicsItem *text, const QPointF &pos, qreal width)
{
    const qreal y = pos.y();

    arrow->setPos(pos);
    text->setPos(width - text->boundingRect().right(), y);
}

// Smooth, unlike the other items aligned to the pixels
class SmoothPathItem : public QGraphicsPathItem
{
public:
    explicit SmoothPathItem(QGraphicsItem *parent) : QGraphicsPathItem(parent)
    {
        setPen(Qt::NoPen);
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
            QWidget *widget = nullptr) override
    {
        const bool antialiased = painter->testRenderHint(QPainter::Antialiasing);

        painter->setRenderHint(QPainter::Antialiasing);
        QGraphicsPathItem::paint(painter, option, widget);
        painter->setRenderHint(QPainter::Antialiasing, antialiased);
    }
};

}

GraphSpeedItem::GraphSpeedItem(QGraphicsItem *parent) :
    QGraphicsRectItem(parent),
    m_flag(new QGraphicsPixmapItem(this)),
    m_inArrow(new SmoothPathItem(this)),
    m_inText(new QGraphicsSimpleTextItem(this)),
    m_outArrow(new SmoothPathItem(this)),
    m_outText(new QGraphicsSimpleTextItem(this))
{
    setPen(Qt::NoPen);

    m_flag->setTransformationMode(Qt::SmoothTransformation);
}

void GraphSpeedItem::setTextVisible(bool v)
{
    m_textVisible = v;

    const std::initializer_list<QGraphicsItem *> items = { m_inArrow, m_inText, m_outArrow,
        m_outText };
    for (auto item : items) {
        item->setVisible(v);
    }

    updateVisible();
}

void GraphSpeedItem::setFlagIconPath(const QString &v)
{
    m_flagIconPath = v;

    updateFlag();
    updateVisible();
}

bool GraphSpeedItem::setText(const QString &inText, const QString &outText)
{
    m_inText->setText(inText);
    m_outText->setText(outText);

    const qreal textWidth =
            qMax(m_inText->boundingRect().width(), m_outText->boundingRect().width());

    if (textWidth <= m_textWidth)
        return false;

    m_textWidth = textWidth;

    return true;
}

void GraphSpeedItem::setColors(const QColor &bgColor, const QColor &inColor, const QColor &outColor,
        const QColor &textColor)
{
    m_bgColor = bgColor;
    m_bgColor.setAlpha(speedBgAlpha);

    updateBackground();

    m_inArrow->setBrush(inColor);
    m_inText->setBrush(textColor);
    m_outArrow->setBrush(outColor);
    m_outText->setBrush(textColor);
}

void GraphSpeedItem::setBackgroundVisible(bool v)
{
    if (m_backgroundVisible == v)
        return;

    m_backgroundVisible = v;

    updateBackground();
}

void GraphSpeedItem::setTextFont(const QFont &font)
{
    m_inText->setFont(font);
    m_outText->setFont(font);

    m_spacing = QFontMetricsF(font).horizontalAdvance(QLatin1String("  "));
    m_textWidth = 0;

    setupArrows(font);
    updateFlag();
}

qreal GraphSpeedItem::rowsWidth() const
{
    if (!m_textVisible) {
        return textLeft();
    }

    const QFontMetricsF metrics(m_inText->font());

    const qreal sampleWidth = metrics.horizontalAdvance(QLatin1String(speedSampleText));

    return textLeft() + m_inArrow->boundingRect().right() + speedArrowSpacing
            + qMax(sampleWidth, m_textWidth);
}

qreal GraphSpeedItem::lineHeight() const
{
    return qMax(textHeight(), m_flag->boundingRect().height());
}

QSizeF GraphSpeedItem::layout(bool rows)
{
    const QSizeF size = layoutTexts(rows);

    m_flag->setPos(0, qRound((size.height() - m_flag->boundingRect().height()) / 2));

    setRect(QRectF(QPointF(), size));

    return size;
}

std::pair<GraphSpeedItem::Part, GraphSpeedItem::Part> GraphSpeedItem::orderedParts() const
{
    const Part in = { m_inArrow, m_inText };
    const Part out = { m_outArrow, m_outText };

    if (m_swapped) {
        return { out, in };
    }

    return { in, out };
}

qreal GraphSpeedItem::textHeight() const
{
    return QFontMetricsF(m_inText->font()).height();
}

qreal GraphSpeedItem::textLeft() const
{
    const qreal flagWidth = m_flag->boundingRect().width();

    return (m_textVisible && flagWidth > 0) ? (flagWidth + m_spacing) : flagWidth;
}

void GraphSpeedItem::updateVisible()
{
    setVisible(m_textVisible || !m_flagIconPath.isEmpty());
}

void GraphSpeedItem::updateFlag()
{
    const int extent = qBound(flagExtentMin, qRound(textHeight()), flagExtentMax);

    m_flag->setPixmap(IconCache::pixmap(m_flagIconPath, extent));
}

void GraphSpeedItem::updateBackground()
{
    setBrush(m_backgroundVisible ? QBrush(m_bgColor) : QBrush(Qt::NoBrush));
}

void GraphSpeedItem::setupArrows(const QFont &font)
{
    // By the text's height
    const qreal textHeight = QFontMetricsF(font).height();
    const QRectF rect(0, textHeight * speedArrowTop, textHeight * speedArrowWidth,
            textHeight * speedArrowHeight);

    m_inArrow->setPath(arrowPath(rect, /*down=*/true));
    m_outArrow->setPath(arrowPath(rect, /*down=*/false));
}

QSizeF GraphSpeedItem::layoutTexts(bool rows)
{
    // The flag alone
    if (!m_textVisible) {
        return { textLeft(), lineHeight() };
    }

    return rows ? layoutRows() : layoutLine();
}

QSizeF GraphSpeedItem::layoutLine()
{
    const auto [first, second] = orderedParts();

    qreal width = layoutSpeedItem(first.arrow, textLeft()) + speedArrowSpacing;
    width = layoutSpeedItem(first.text, width) + m_spacing;
    width = layoutSpeedItem(second.arrow, width) + speedArrowSpacing;
    width = layoutSpeedItem(second.text, width);

    return { width, lineHeight() };
}

QSizeF GraphSpeedItem::layoutRows()
{
    // The in and out rows: the arrows at the left, the texts at the right
    const auto [first, second] = orderedParts();

    const qreal left = textLeft();
    const qreal width = rowsWidth();
    const qreal height = textHeight();

    layoutSpeedRow(first.arrow, first.text, { left, 0 }, width);
    layoutSpeedRow(second.arrow, second.text, { left, height }, width);

    return { width, height * 2 };
}
