#include "graphplot.h"

#include <QDateTime>
#include <QGraphicsItem>
#include <QMouseEvent>
#include <QtMath>

#include "graphbarsitem.h"
#include "graphlineitem.h"
#include "graphspeeditem.h"

namespace {

inline constexpr int risingMsecs = 400;
inline constexpr int scaleMsecs = 400;
inline constexpr qreal lineCenterOffset = 1.5; // device pixels: a line of 2 is above the value
inline constexpr int mouseMoveDistance = 3;

// At the area's side, centered on the center along the side
QPointF speedSidePos(
        GraphSide position, const QRectF &area, const QPointF &center, const QSizeF &size)
{
    const qreal x = center.x() - size.width() / 2;
    const qreal y = center.y() - size.height() / 2;

    switch (position) {
    case GraphSideBottom:
        return { x, area.bottom() - size.height() };
    case GraphSideLeft:
        return { area.left(), y };
    case GraphSideRight:
        return { area.right() - size.width(), y };
    default: // GraphSideTop
        return { x, area.top() };
    }
}

int risingHeight(int height, double ratio)
{
    return (height > 0) ? qMax(qRound(height * ratio), 1) : 0;
}

GraphColumn risingColumn(const GraphColumn &column, double ratio)
{
    GraphColumn rising = column;
    rising.inHeight = risingHeight(column.inHeight, ratio);
    rising.outHeight = risingHeight(column.outHeight, ratio);
    rising.totalHeight = risingHeight(column.totalHeight, ratio);

    return rising;
}

void setRisingBar(GraphBarsItem *item, const QRectF &rect, const QVector<QRectF> &neighbors)
{
    QVector<QRectF> rects;
    GraphBarsRects::appendBar(rects, rect);

    item->setRects(rects, neighbors);
}

}

GraphPlot::GraphPlot(QWidget *parent) : GraphBasePlot(parent)
{
    setupItems();
    setupScrollTimer();
    setupRisingAnimation();
    setupScaleAnimation();
}

void GraphPlot::setGraphVisible(bool v)
{
    if (m_graphVisible == v)
        return;

    m_graphVisible = v;

    updateGraphItemsVisible();

    if (!v) {
        stopGraphAnimations();
    }

    setAxesChanged(); // the graph or the text alone is laid out
}

void GraphPlot::setAnimated(bool v)
{
    m_animated = v;

    m_risingAnimation.setEnabled(v);
    m_scaleAnimation.setEnabled(v);
}

void GraphPlot::setGraphType(GraphType v)
{
    if (m_graphType == v)
        return;

    m_graphType = v;

    updateItemsVisible();
}

bool GraphPlot::speedVisible() const
{
    return m_speedBox->textVisible();
}

QString GraphPlot::formatSpeed(qint64 bitsPerSecond) const
{
    return FormatUtil::formatSpeed(bitsPerSecond, unitFormat(), m_speedPower, m_speedPrecision);
}

void GraphPlot::setSpeedVisible(bool v)
{
    if (m_speedBox->textVisible() == v)
        return;

    m_speedBox->setTextVisible(v);

    setAxesChanged(); // the speed column is changed
}

void GraphPlot::setSpeedPosition(GraphSide v)
{
    if (m_speedPosition == v)
        return;

    m_speedPosition = v;

    setAxesChanged(); // the speed's margin is changed
}

void GraphPlot::setSpeedInside(bool v)
{
    if (m_speedInside == v)
        return;

    m_speedInside = v;

    // The outside speed is out of the plot area
    m_speedBox->setParentItem(v ? plotArea() : nullptr);

    setAxesChanged();
}

void GraphPlot::setSpeedSwapped(bool v)
{
    // Laid out by the next replot: the box's size is the same
    m_speedBox->setSwapped(v);
}

void GraphPlot::setSpeedText(const QString &inText, const QString &outText)
{
    if (m_speedBox->setText(inText, outText)) {
        setAxesChanged(); // the speed column may be widened
    }
}

void GraphPlot::setFlagVisible(bool v)
{
    if (m_flagVisible == v)
        return;

    m_flagVisible = v;

    if (!v) {
        setFlagIconPath({});
    }
}

void GraphPlot::setFlagIconPath(const QString &iconPath)
{
    if (m_speedBox->flagIconPath() == iconPath)
        return;

    m_speedBox->setFlagIconPath(iconPath);

    setAxesChanged(); // the speed column may be changed
}

GraphPoint GraphPlot::pointAt(qint64 unixTime) const
{
    return m_points.pointAt(unixTime);
}

void GraphPlot::setColors(const ColorArray &colors)
{
    GraphBasePlot::setColors(colors);

    // Graph Rising Bars
    setBarsColor(m_risingIn, colors[GraphColorIn]);
    setBarsColor(m_risingOut, colors[GraphColorOut]);
    setBarsColor(m_risingTotal, colors[GraphColorTotal]);

    // Graph Lines
    m_lineTotal->setColor(colors[GraphColorTotal]);
    m_fillIn->setColor(colors[GraphColorIn]);
    m_fillOut->setColor(colors[GraphColorOut]);
    m_lineIn->setColor(colors[GraphColorIn]);
    m_lineOut->setColor(colors[GraphColorOut]);

    // Text Speed
    m_speedBox->setColors(colors[GraphColorBg], colors[GraphColorIn], colors[GraphColorOut],
            colors[GraphColorSpeedLabel]);
}

void GraphPlot::setSpeedLabelFont(const QFont &font)
{
    m_speedBox->setTextFont(font);

    setAxesChanged(); // the speed column is changed
}

void GraphPlot::addPoint(const GraphPoint &point)
{
    m_points.add(point, m_maxSeconds);
}

qint64 GraphPlot::unixTimeAt(int x) const
{
    // The bars are scrolled
    const int pixel = qRound((x - bars()->x()) * devicePixelRatioF());

    return m_points.lastUnixTime() - qCeil(qreal(lastSecondLeft() - pixel) / this->secondPixels());
}

void GraphPlot::cancelMousePressAndDragging()
{
    m_mousePressed = false;
    m_mouseDragging = false;
}

void GraphPlot::replot()
{
    if (!m_graphVisible) {
        redrawText();
        return;
    }

    const quint64 bits = maxBits(keyLower());
    m_barsEmpty = (bits == 0);

    animateValueUpper(targetValueUpper(bits));
    startRising(m_points.lastUnixTime() - 1); // the last complete second

    redraw();
    updateScroll();
}

void GraphPlot::hideEvent(QHideEvent *event)
{
    GraphBasePlot::hideEvent(event);

    m_scrollTimer.stop(); // the hidden graph isn't replotted
}

void GraphPlot::mousePressEvent(QMouseEvent *event)
{
    GraphBasePlot::mousePressEvent(event);
    event->accept();

    m_mousePressed = true;
    m_mouseHasMoved = false;
    m_mousePressPos = event->position().toPoint();
}

void GraphPlot::mouseDoubleClickEvent(QMouseEvent *event)
{
    GraphBasePlot::mouseDoubleClickEvent(event);
    event->accept();

    emit mouseDoubleClick(event);
}

void GraphPlot::mouseMoveEvent(QMouseEvent *event)
{
    GraphBasePlot::mouseMoveEvent(event);

    if (!m_mousePressed || !checkMouseHasMoved(event))
        return;

    if (!m_mouseDragging) {
        m_mouseDragging = true;
        emit mouseDragBegin(event);
    }

    emit mouseDragMove(event);
}

void GraphPlot::mouseReleaseEvent(QMouseEvent *event)
{
    GraphBasePlot::mouseReleaseEvent(event);

    if (!m_mousePressed)
        return;

    m_mousePressed = false;

    if (m_mouseDragging) {
        m_mouseDragging = false;
        emit mouseDragEnd(event);
    } else if (event->button() == Qt::RightButton) {
        emit mouseRightClick(event);
    }
}

void GraphPlot::updateItemsVisible()
{
    // The hidden graphs' bars are empty
    for (auto item : { barsIn(), barsOut(), barsTotal() }) {
        item->setVisible(!isLine());
    }

    updateLinesVisible();
}

void GraphPlot::updateGraph()
{
    updateBars();
    updateRisingBars();
    updateSpeedBox();
}

void GraphPlot::updateBarsOutline()
{
    GraphBasePlot::updateBarsOutline();

    // A device pixel's outline
    const qreal width = 1 / devicePixelRatioF();

    for (auto item : { m_risingIn, m_risingOut, m_risingTotal }) {
        item->setOutlineWidth(width);
    }
}

bool GraphPlot::checkMouseHasMoved(QMouseEvent *event)
{
    if (!m_mouseHasMoved) {
        const QPoint offset = event->position().toPoint() - m_mousePressPos;

        m_mouseHasMoved = (offset.manhattanLength() > mouseMoveDistance);
    }

    return m_mouseHasMoved;
}

void GraphPlot::setupItems()
{
    // Graph Rising Bars
    m_risingIn = new GraphBarsItem(barsIn());
    m_risingOut = new GraphBarsItem(barsOut());
    m_risingTotal = new GraphBarsItem(barsTotal());

    // Graph Lines: The total is below, with the area's fill
    m_lineTotal = new GraphLineItem(bars());
    m_lineTotal->setFillVisible(true);

    // Without the total: the in and out areas' fills are below both lines
    m_fillIn = new GraphLineItem(bars());
    m_fillOut = new GraphLineItem(bars());

    for (auto item : { m_fillIn, m_fillOut }) {
        item->setLineVisible(false);
        item->setFillVisible(true);
    }

    m_lineIn = new GraphLineItem(bars());
    m_lineOut = new GraphLineItem(bars());

    updateItemsVisible();

    // Text Speed
    m_speedBox = new GraphSpeedItem(plotArea());
}

void GraphPlot::setupScrollTimer()
{
    m_scrollTimer.setSingleShot(true);
    m_scrollTimer.setTimerType(Qt::PreciseTimer);

    connect(&m_scrollTimer, &QTimer::timeout, this, &GraphPlot::updateScroll);
}

void GraphPlot::setupRisingAnimation()
{
    m_risingAnimation.setEnabled(m_animated);
    m_risingAnimation.setDuration(risingMsecs);
    m_risingAnimation.setEasingCurve(QEasingCurve::OutCubic);

    connect(&m_risingAnimation, &GraphAnimation::valueChanged, this, &GraphPlot::updateRisingBars);
}

void GraphPlot::setupScaleAnimation()
{
    m_scaleAnimation.setEnabled(m_animated);
    m_scaleAnimation.setDuration(scaleMsecs);
    m_scaleAnimation.setEasingCurve(QEasingCurve::OutCubic);

    connect(&m_scaleAnimation, &GraphAnimation::valueChanged, this, &GraphPlot::updateScale);
}

void GraphPlot::updateGraphItemsVisible()
{
    axes().setVisible(m_graphVisible);
    bars()->setVisible(m_graphVisible);
}

void GraphPlot::stopGraphAnimations()
{
    m_scrollTimer.stop();
    m_risingAnimation.stop();
    m_scaleAnimation.stop();

    // The stopped scale is at its target
    setValueUpper(m_valueTarget);
}

void GraphPlot::updateLinesVisible()
{
    const bool isLine = this->isLine();
    const bool isInOutFilled = isLine && !totalVisible();

    m_lineTotal->setVisible(isLine && totalVisible());
    m_fillIn->setVisible(isInOutFilled && inVisible());
    m_fillOut->setVisible(isInOutFilled && outVisible());
    m_lineIn->setVisible(isLine && inVisible());
    m_lineOut->setVisible(isLine && outVisible());
}

int GraphPlot::secondPixels() const
{
    // Device pixels per second: the bars are aligned to them to keep their widths on scroll
    return qMax(qRound(m_barWidth * devicePixelRatioF()), 1);
}

int GraphPlot::lastSecondLeft() const
{
    // In device pixels: the last column's left edge, its center is at the graph's right edge
    return qFloor((axisRect().left() + axisRect().width()) * devicePixelRatioF())
            - secondPixels() / 2;
}

int GraphPlot::keyRangeSize() const
{
    const int width = axisRect().isNull() ? viewport()->width() : axisRect().width();
    const int widthPixels = qFloor(width * devicePixelRatioF());

    // Include the partially visible second
    return qMax(widthPixels / secondPixels(), 0) + 1;
}

qint64 GraphPlot::keyLower() const
{
    return m_points.lastUnixTime() - keyRangeSize();
}

quint64 GraphPlot::maxBits(qint64 keyLower) const
{
    quint64 bits = 0;

    for (const auto &point : m_points) {
        if (point.unixTime >= keyLower) {
            bits = qMax(bits, visibleMaxBits(point));
        }
    }

    return bits;
}

double GraphPlot::targetValueUpper(quint64 bits) const
{
    if (m_fixedValueMax > 0)
        return double(m_fixedValueMax);

    // Keep the current range for empty traffic
    return (bits > 0) ? (bits * valueHeadroom) : m_valueTarget;
}

void GraphPlot::animateValueUpper(double v)
{
    if (m_valueTarget == v)
        return;

    m_valueTarget = v;

    // The first layout isn't animated
    if (axisRect().isNull()) {
        setValueUpper(v);
        return;
    }

    // Change the scale smoothly from the shown one
    m_scaleAnimation.start(valueUpper(), v);
}

void GraphPlot::updateScale(double value)
{
    setValueUpper(value);

    if (axesChanged()) {
        redraw();
    }
}

void GraphPlot::redrawText()
{
    // The text alone depends on the view's size only
    if (takeAxesChanged()) {
        layoutText();
    }

    updateSpeedBox();
}

void GraphPlot::layoutText()
{
    // The text is clipped by the view
    plotArea()->setRect(viewport()->rect());

    updateBorder();
}

void GraphPlot::startRising(qint64 unixTime)
{
    if (m_risingTime == unixTime)
        return; // keep rising on resize, options' change

    m_risingTime = unixTime;

    m_risingAnimation.stop();

    // The lines are changed at once: they are repainted entirely
    if (isLine())
        return;

    // Nothing to rise for an empty traffic
    if (visibleMaxBits(pointAt(unixTime)) == 0)
        return;

    m_risingAnimation.start(0.0, 1.0);
}

void GraphPlot::updateBars()
{
    if (isLine()) {
        // A second beyond the left edge keeps the clipped curve's shape on scroll
        updateLines(visibleColumns(keyLower() - 1));
        return;
    }

    const QVector<GraphColumn> columns = visibleColumns(keyLower());

    GraphBarsRects bars;

    m_risingColumn = {};
    m_risingNeighbors = {};

    updateBarsOutline();

    for (const GraphColumn &column : columns) {
        // The rising bars are drawn separately
        if (column.unixTime == m_risingTime) {
            m_risingColumn = column;
            continue;
        }

        const GraphColumnRects rects = columnRects(column);

        // The rising bars are outlined with their neighbors
        if (qAbs(column.unixTime - m_risingTime) == 1) {
            m_risingNeighbors.append(rects);
        }

        bars.append(rects);
    }

    setBarsRects(bars);
}

void GraphPlot::updateRisingBars()
{
    // The lines have no rising points
    if (isLine())
        return;

    const double ratio = m_risingAnimation.currentValue();
    const GraphColumnRects rects = columnRects(risingColumn(m_risingColumn, ratio));

    setRisingBar(m_risingIn, rects.in, m_risingNeighbors.in);
    setRisingBar(m_risingOut, rects.out, m_risingNeighbors.out);
    setRisingBar(m_risingTotal, rects.total, m_risingNeighbors.total);
}

void GraphPlot::updateLines(const QVector<GraphColumn> &columns)
{
    // The lines are clipped by the plot area's left edge
    GraphLinePoints points;

    appendLineStart(points, columns);

    // Without the current incomplete second
    const int completeCount = int(columns.size()) - 1;

    for (int i = 0; i < completeCount; ++i) {
        appendLinePoints(points, columns.at(i));
    }

    appendLineEnd(points, columns);

    m_lineIn->setPoints(points.in);
    m_lineOut->setPoints(points.out);
    m_lineTotal->setPoints(points.total);
    m_fillIn->setPoints(points.in);
    m_fillOut->setPoints(points.out);
}

void GraphPlot::appendLineStart(GraphLinePoints &points, const QVector<GraphColumn> &columns) const
{
    // Only the lines started inside the plot, without older points, rise from the zero
    if (columns.isEmpty() || columns.constFirst().unixTime != m_points.firstUnixTime())
        return;

    // From the first column's left edge
    const GraphColumn &first = columns.constFirst();
    const GraphColumn start = { first.unixTime, first.x - first.width / 2, first.width };

    appendLinePoints(points, start);
}

void GraphPlot::appendLineEnd(GraphLinePoints &points, const QVector<GraphColumn> &columns) const
{
    if (columns.size() < 2)
        return;

    // The last complete second's value is held beyond the right edge scrolled by a second
    const GraphColumn &current = columns.constLast();

    GraphColumn end = columns.at(columns.size() - 2);
    end.x = current.x + 2 * current.width;

    appendLinePoints(points, end);
}

void GraphPlot::appendLinePoints(GraphLinePoints &points, const GraphColumn &column) const
{
    points.in.append(linePoint(column, column.inHeight));
    points.out.append(linePoint(column, column.outHeight));
    points.total.append(linePoint(column, column.totalHeight));
}

void GraphPlot::updateScroll()
{
    // Without animation or for the empty bars, which look the same when scrolled by a second,
    // don't wake up to scroll by pixels
    if (!m_animated || m_barsEmpty) {
        bars()->setX(0);
        return;
    }

    // Move the bars to the left smoothly: by a device pixel, up to the next second
    const int secondPixels = this->secondPixels();
    const qint64 msecs = QDateTime::currentMSecsSinceEpoch() - m_points.lastUnixTime() * 1000;
    const int shift = int(qBound(qint64(0), msecs * secondPixels / 1000, qint64(secondPixels)));

    bars()->setX(-shift / devicePixelRatioF());

    if (shift < secondPixels) {
        // Wait for the next pixel
        const qint64 nextMsecs = ((shift + 1) * 1000 + secondPixels - 1) / secondPixels;
        m_scrollTimer.start(int(nextMsecs - msecs));
    }
}

void GraphPlot::updateSpeedBox()
{
    const QSizeF size = m_speedBox->layout(isSpeedRows());

    m_speedBox->setPos(speedBoxPos(size));

    // Outside the graph there is only the view's background under the text
    m_speedBox->setBackgroundVisible(m_speedInside && m_graphVisible);
}

bool GraphPlot::isSpeedRows() const
{
    // The rows at the sides: the line would take the graph's width
    return m_speedPosition == GraphSideLeft || m_speedPosition == GraphSideRight;
}

bool GraphPlot::isSpeedOutside() const
{
    return !m_speedInside && m_graphVisible && m_speedBox->isVisible();
}

QMargins GraphPlot::speedMargins() const
{
    if (!isSpeedOutside())
        return {};

    const int width = qCeil(m_speedBox->rowsWidth()) + GraphAxes::axisPadding * 2;
    const int height = qCeil(m_speedBox->lineHeight()) + GraphAxes::axisPadding * 2;

    switch (m_speedPosition) {
    case GraphSideBottom:
        return { 0, 0, 0, height };
    case GraphSideLeft:
        return { width, 0, 0, 0 };
    case GraphSideRight:
        return { 0, 0, width, 0 };
    default: // GraphSideTop
        return { 0, height, 0, 0 };
    }
}

QPointF GraphPlot::speedBoxPos(const QSizeF &size) const
{
    const QRectF viewRect = viewport()->rect();

    // The text alone is in the view's center
    if (!m_graphVisible) {
        const QPointF pos = viewRect.center() - QPointF(size.width(), size.height()) / 2;
        return pos.toPoint();
    }

    // Inside at the axis rectangle's side, else at the view's side
    const int edge = borderWidth() + GraphAxes::axisPadding;
    const QRectF area = m_speedInside
            ? QRectF(axisRect()).adjusted(GraphAxes::axisPadding, 0, -GraphAxes::axisPadding, 0)
            : viewRect.adjusted(edge, edge, -edge, -edge);

    // Centered on the graph
    const QPointF pos = speedSidePos(m_speedPosition, area, QRectF(axisRect()).center(), size);

    return pos.toPoint();
}

QVector<GraphColumn> GraphPlot::visibleColumns(qint64 keyLower) const
{
    const qreal dpr = devicePixelRatioF();
    const int secondPixels = this->secondPixels();
    const qreal barWidth = secondPixels / dpr; // without gaps

    const int lastLeft = lastSecondLeft();
    const qint64 keyUpper = m_points.lastUnixTime();

    QVector<GraphColumn> columns;

    for (const auto &point : std::as_const(m_points)) {
        if (point.unixTime < keyLower)
            continue;

        const qreal x = (lastLeft - int(keyUpper - point.unixTime) * secondPixels) / dpr;

        columns.append(columnAt(x, barWidth, point));
    }

    return columns;
}

QPointF GraphPlot::linePoint(const GraphColumn &column, int height) const
{
    const qreal y = (barsBottom() - lineCenterOffset - height) / devicePixelRatioF();

    return { column.x + column.width / 2, y };
}
