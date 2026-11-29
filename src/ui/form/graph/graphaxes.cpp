#include "graphaxes.h"

#include <QFontMetricsF>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QPainterPath>
#include <QPen>
#include <QtMath>

namespace {

inline constexpr int axisMarginTop = 2;
inline constexpr int tickLength = 5;
inline constexpr int subTickLength = 2;
inline constexpr int tickLabelPadding = 4;
inline constexpr int unitLabelPadding = 6;
inline constexpr int gridLineWidth = 2;

void addHLine(QPainterPath &path, int x1, int x2, qreal y)
{
    path.moveTo(x1, y);
    path.lineTo(x2, y);
}

void addVLine(QPainterPath &path, int x, qreal y1, qreal y2)
{
    path.moveTo(x, y1);
    path.lineTo(x, y2);
}

void addHLines(QPainterPath &path, const QVector<int> &ys, const QRect &axisRect)
{
    const int bottom = axisRect.bottom();

    for (const int y : ys) {
        // No line at the zero
        if (y < bottom) {
            addHLine(path, axisRect.left(), axisRect.right(), y);
        }
    }
}

QPen gridPen(const QColor &color)
{
    QPen pen(color, gridLineWidth);
    pen.setCosmetic(true);
    pen.setDashPattern({ 2, 1 }); // in the line widths: as Qt::DashLine of 1 pixel's width
    pen.setCapStyle(Qt::FlatCap); // the square caps fill the gaps

    return pen;
}

void addTicks(QPainterPath &path, const QVector<int> &ys, const QRect &axisRect, int length)
{
    const int left = axisRect.left();
    const int right = axisRect.right() + 1;

    for (const int y : ys) {
        addHLine(path, left - length, left, y);
        addHLine(path, right, right + length, y);
    }
}

}

void GraphAxes::setGridVisible(bool v)
{
    m_gridVisible = v;

    updateItemsVisible();
}

void GraphAxes::setYAxisLabelsVisible(bool v)
{
    m_yAxisLabelsVisible = v;

    updateItemsVisible();
}

void GraphAxes::setVisible(bool v)
{
    m_visible = v;

    updateItemsVisible();
}

void GraphAxes::setColors(
        const QColor &gridColor, const QColor &axisColor, const QColor &tickLabelColor)
{
    m_grid->setPen(gridPen(gridColor));
    m_lines->setPen(QPen(axisColor, 0, Qt::SolidLine, Qt::SquareCap));

    m_tickLabelColor = tickLabelColor;

    updateTickLabelsStyle();
}

void GraphAxes::setTickLabelFont(const QFont &font)
{
    m_tickLabelFont = font;

    updateTickLabelsStyle();
}

void GraphAxes::setupGrid(QGraphicsScene *scene)
{
    m_grid = scene->addPath(QPainterPath());
}

void GraphAxes::setupAxes(QGraphicsScene *scene)
{
    // Axis
    m_lines = scene->addPath(QPainterPath());

    // Y Axis Labels: The tick and unit labels are hidden together
    m_yAxisLabels = scene->addRect(QRectF(), Qt::NoPen);

    // Unit Label: Vertical
    m_unitLabel = new QGraphicsSimpleTextItem(m_yAxisLabels);
    m_unitLabel->setRotation(-90);
}

void GraphAxes::layout(const GraphAxesView &view, const QMargins &speedMargins, double valueUpper)
{
    m_speedMargins = speedMargins;

    AxisTicks axisTicks;
    m_ticker.generate(valueUpper, minTickStep(view, valueUpper), axisTicks);

    m_unitLabel->setText(axisTicks.unit);

    const int tickLabelsWidth = setupTickLabels(axisTicks.labels);
    m_axisRect = axisRect(view, tickLabelsWidth);

    const QVector<int> tickYs = valuesToPixels(axisTicks.ticks, valueUpper);
    const QVector<int> subTickYs = valuesToPixels(axisTicks.subTicks, valueUpper);

    updateGrid(tickYs);
    updateLines(view, tickYs, subTickYs);
    updateTickLabels(view, tickYs);
    updateUnitLabel(view);
}

int GraphAxes::barsBottom(const GraphAxesView &view) const
{
    const int viewHeight = view.rect.height();

    // In device pixels: up to the X axis line of a device pixel above the bottom margin
    const int bottomMargin = this->bottomMargin();
    if (bottomMargin > 0) {
        return qRound((viewHeight - view.borderWidth - bottomMargin) * view.dpr);
    }

    // Up to the view's bottom or to the border's line of device pixels
    return qRound(viewHeight * view.dpr) - view.borderPixels;
}

void GraphAxes::updateItemsVisible()
{
    m_grid->setVisible(m_visible && m_gridVisible);
    m_lines->setVisible(m_visible);
    m_yAxisLabels->setVisible(m_visible && m_yAxisLabelsVisible);
}

void GraphAxes::setupTickLabelStyle(QGraphicsSimpleTextItem *label) const
{
    label->setFont(m_tickLabelFont);
    label->setBrush(m_tickLabelColor);
}

void GraphAxes::updateTickLabelsStyle()
{
    for (auto label : std::as_const(m_tickLabels)) {
        setupTickLabelStyle(label);
    }

    setupTickLabelStyle(m_unitLabel);
}

int GraphAxes::setupTickLabels(const QStringList &labels)
{
    const int count = labels.size();

    // Add missing labels
    while (m_tickLabels.size() < count) {
        auto label = new QGraphicsSimpleTextItem(m_yAxisLabels);
        setupTickLabelStyle(label);

        m_tickLabels.append(label);
    }

    // Hide extra labels
    for (int i = count; i < m_tickLabels.size(); ++i) {
        m_tickLabels.at(i)->hide();
    }

    int maxWidth = 0;

    for (int i = 0; i < count; ++i) {
        auto label = m_tickLabels.at(i);
        label->setText(labels.at(i));

        maxWidth = qMax(maxWidth, qCeil(label->boundingRect().width()));
    }

    return maxWidth;
}

QRect GraphAxes::axisRect(const GraphAxesView &view, int tickLabelsWidth) const
{
    const int border = view.borderWidth;
    const int ticksWidth = axisTickLength();
    const QMargins &speed = m_speedMargins;
    const int leftWidth = speed.left() + yAxisLabelsWidth(tickLabelsWidth) + ticksWidth;
    // The base line is on the border without the speed, labels and ticks
    const int leftMargin = (leftWidth > 0) ? border + leftWidth : 0;
    // The bars are up to the right edge without the ticks, the speed and the right line
    const int rightWidth = ticksWidth + speed.right();
    const int rightMargin = border + rightWidth + axisLineWidth(GraphSideRight, rightWidth);
    const int topMargin = border + axisMarginTop + speed.top();
    const int bottomMargin = border + this->bottomMargin();

    return view.rect.adjusted(leftMargin, topMargin, -rightMargin, -bottomMargin);
}

double GraphAxes::minTickStep(const GraphAxesView &view, double valueUpper) const
{
    // The ticks are apart by the labels' height at least, also without the labels
    const int axisHeight = axisRect(view, 0).height();
    if (axisHeight <= 0)
        return 0;

    const qreal labelHeight = QFontMetricsF(m_tickLabelFont).height();

    return valueUpper * labelHeight / axisHeight;
}

int GraphAxes::axisLineWidth(GraphSide side, int marginWidth) const
{
    // A pixel for the line at the view's side without a margin
    return (marginWidth == 0 && hasAxisLine(side)) ? 1 : 0;
}

int GraphAxes::bottomMargin() const
{
    const int speedHeight = m_speedMargins.bottom();

    return speedHeight + axisLineWidth(GraphSideBottom, speedHeight);
}

int GraphAxes::axisTickLength() const
{
    return m_axisTicksVisible ? tickLength : 0;
}

int GraphAxes::unitLabelWidth() const
{
    // The vertical label's width is its text's height
    return qCeil(m_unitLabel->boundingRect().height()) + unitLabelPadding;
}

int GraphAxes::yAxisLabelsWidth(int tickLabelsWidth) const
{
    if (!yAxisLabelsVisible())
        return 0;

    return axisPadding + unitLabelWidth() + tickLabelPadding + tickLabelsWidth;
}

void GraphAxes::updateGrid(const QVector<int> &tickYs)
{
    QPainterPath path;
    addHLines(path, tickYs, m_axisRect);

    m_grid->setPath(path);
}

void GraphAxes::updateLines(
        const GraphAxesView &view, const QVector<int> &tickYs, const QVector<int> &subTickYs)
{
    const int right = m_axisRect.right() + 1;
    const int top = m_axisRect.bottom() - m_axisRect.height();
    // The vertical lines are up to the X axis line's place
    const qreal bottom =
            (bottomMargin() > 0) ? barsBottom(view) / view.dpr : qreal(m_axisRect.bottom());

    QPainterPath path;

    // Base Line
    if (hasAxisLine(GraphSideLeft)) {
        addVLine(path, m_axisRect.left(), bottom, top);
    }

    // Top Line: Between the bars and the speed above them
    if (hasAxisLine(GraphSideTop)) {
        addHLine(path, m_axisRect.left(), right, top);
    }

    // Right Line: Between the bars and the ticks or the speed at the right
    if (hasAxisLine(GraphSideRight)) {
        addVLine(path, right, bottom, top);
    }

    // X Axis Line: Between the bars and the speed below them
    if (hasAxisLine(GraphSideBottom)) {
        addHLine(path, m_axisRect.left(), right, bottom);
    }

    // Ticks
    if (m_axisTicksVisible) {
        addTicks(path, tickYs, m_axisRect, tickLength);
        addTicks(path, subTickYs, m_axisRect, subTickLength);
    }

    m_lines->setPath(path);
}

void GraphAxes::updateTickLabels(const GraphAxesView &view, const QVector<int> &tickYs)
{
    const QRect &viewRect = view.rect;
    const int labelsRight = m_axisRect.left() - axisTickLength() - tickLabelPadding;
    const int count = tickYs.size();

    for (int i = 0; i < count; ++i) {
        auto label = m_tickLabels.at(i);
        const QRectF rect = label->boundingRect();
        const int y = qRound(tickYs.at(i) - rect.height() / 2);

        label->setPos(qRound(labelsRight - rect.width()), y);

        // Hide the label clipped by the view's border
        label->setVisible(y >= viewRect.top() && y + rect.height() <= viewRect.bottom());
    }
}

void GraphAxes::updateUnitLabel(const GraphAxesView &view)
{
    const QRectF rect = m_unitLabel->boundingRect();
    const double centerY = m_axisRect.top() + m_axisRect.height() / 2.0;

    // The rotated label's text goes up from its position
    const int x = view.borderWidth + m_speedMargins.left() + axisPadding;

    m_unitLabel->setPos(x, qRound(centerY + rect.width() / 2));

    // Hide the label clipped by the view's border
    m_unitLabel->setVisible(rect.width() <= view.rect.height());
}

int GraphAxes::valueToPixel(double value, double valueUpper) const
{
    // Values above the range are clipped anyway
    const double ratio = qMin(value / valueUpper, 1.0);

    return qRound(m_axisRect.bottom() - ratio * m_axisRect.height());
}

QVector<int> GraphAxes::valuesToPixels(const QVector<double> &values, double valueUpper) const
{
    QVector<int> pixels;
    pixels.reserve(values.size());

    for (const double value : values) {
        pixels.append(valueToPixel(value, valueUpper));
    }

    return pixels;
}
