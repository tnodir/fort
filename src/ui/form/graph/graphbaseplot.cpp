#include "graphbaseplot.h"

#include <QGraphicsItem>
#include <QGraphicsScene>

#include "graphbarsitem.h"

namespace {

inline constexpr int barOutlineDarker = 150; // as in NetTraffic

// The constant colors with a palette: as the graph's default ones
inline constexpr QRgb inColor = qRgb(52, 196, 84);
inline constexpr QRgb outColor = qRgb(235, 71, 63);
inline constexpr QRgb totalColor = qRgb(245, 184, 0);

inline constexpr QEvent::Type pixelRatioChangeEvent =
#if QT_VERSION < QT_VERSION_CHECK(6, 6, 0)
        QEvent::ScreenChangeInternal;
#else
        QEvent::DevicePixelRatioChange;
#endif

template<typename T>
T *createNoPenItem(QGraphicsItem *parent)
{
    auto item = new T(parent);
    item->setPen(Qt::NoPen);

    return item;
}

}

void GraphBarsRects::append(const GraphColumnRects &rects)
{
    appendBar(in, rects.in);
    appendBar(out, rects.out);
    appendBar(total, rects.total);
}

void GraphBarsRects::appendBar(QVector<QRectF> &rects, const QRectF &rect)
{
    if (!rect.isEmpty()) {
        rects.append(rect);
    }
}

GraphBasePlot::GraphBasePlot(QWidget *parent) : QGraphicsView(parent)
{
    setupView();
    setupItems();
}

void GraphBasePlot::setTotalVisible(bool v)
{
    m_totalVisible = v;

    updateItemsVisible();
}

void GraphBasePlot::setInVisible(bool v)
{
    m_inVisible = v;

    updateItemsVisible();
}

void GraphBasePlot::setOutVisible(bool v)
{
    m_outVisible = v;

    updateItemsVisible();
}

void GraphBasePlot::setAxisLines(int v)
{
    if (m_axes.axisLines() == v)
        return;

    m_axes.setAxisLines(v);

    m_axesChanged = true;
}

void GraphBasePlot::setAxisTicksVisible(bool v)
{
    if (m_axes.axisTicksVisible() == v)
        return;

    m_axes.setAxisTicksVisible(v);

    m_axesChanged = true;
}

void GraphBasePlot::setGridVisible(bool v)
{
    m_axes.setGridVisible(v);
}

void GraphBasePlot::setYAxisLabelsVisible(bool v)
{
    if (m_axes.yAxisLabelsVisible() == v)
        return;

    m_axes.setYAxisLabelsVisible(v);

    m_axesChanged = true;
}

void GraphBasePlot::setBorderWidth(int v)
{
    if (m_borderWidth == v)
        return;

    m_borderWidth = v;

    m_axesChanged = true;
}

void GraphBasePlot::setUnitFormat(FormatUtil::SizeFormat v)
{
    m_axes.setUnitFormat(v);

    m_axesChanged = true; // the tick labels are changed
}

void GraphBasePlot::setColors(const ColorArray &colors)
{
    // Background Color
    const QColor bgColor = colors[GraphColorBg];
    const bool isTransparentBg = (bgColor == Qt::transparent);

    setBackgroundBrush(isTransparentBg ? QBrush(Qt::NoBrush) : QBrush(bgColor));

    // Graph Inbound, Outbound, Total
    setBarsColor(m_barsIn, colors[GraphColorIn]);
    setBarsColor(m_barsOut, colors[GraphColorOut]);
    setBarsColor(m_barsTotal, colors[GraphColorTotal]);

    // Border
    m_border->setBrush(colors[GraphColorBorder]);

    // Grid, Axis, Tick Labels
    m_axes.setColors(colors[GraphColorGrid], colors[GraphColorAxis], colors[GraphColorTickLabel]);
}

void GraphBasePlot::setPaletteColors(const QPalette &palette)
{
    const QColor axisColor = palette.color(QPalette::Mid);
    const QColor textColor = palette.color(QPalette::Text);

    ColorArray colors(GraphColorCount);
    colors[GraphColorBg] = palette.color(QPalette::Base);
    colors[GraphColorBorder] = axisColor;
    colors[GraphColorIn] = QColor(inColor);
    colors[GraphColorOut] = QColor(outColor);
    colors[GraphColorTotal] = QColor(totalColor);
    colors[GraphColorAxis] = axisColor;
    colors[GraphColorTickLabel] = textColor;
    colors[GraphColorSpeedLabel] = textColor;
    colors[GraphColorGrid] = palette.color(QPalette::Midlight);

    setColors(colors);
}

void GraphBasePlot::setTickLabelFont(const QFont &font)
{
    m_axes.setTickLabelFont(font);

    m_axesChanged = true; // the tick labels' sizes are changed
}

bool GraphBasePlot::event(QEvent *event)
{
    const bool res = QGraphicsView::event(event);

    if (event->type() == pixelRatioChangeEvent) {
        m_axesChanged = true; // laid out in device pixels

        emit pixelRatioChanged();
    }

    return res;
}

void GraphBasePlot::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);

    setSceneRect(viewport()->rect());

    m_axesChanged = true;

    emit resized(event);
}

bool GraphBasePlot::takeAxesChanged()
{
    if (!m_axesChanged)
        return false;

    m_axesChanged = false;

    return true;
}

void GraphBasePlot::setValueUpper(double v)
{
    if (m_valueUpper == v)
        return;

    m_valueUpper = v;
    m_axesChanged = true;
}

GraphBits GraphBasePlot::visibleBits(const GraphPoint &point) const
{
    return {
        m_inVisible ? point.inBits : 0,
        m_outVisible ? point.outBits : 0,
        m_totalVisible ? (point.inBits + point.outBits) : 0,
    };
}

quint64 GraphBasePlot::visibleMaxBits(const GraphPoint &point) const
{
    const GraphBits bits = visibleBits(point);

    return std::max({ bits.in, bits.out, bits.total });
}

void GraphBasePlot::redraw()
{
    // The axes depend on the value range, the view's size and the tick labels only
    if (takeAxesChanged()) {
        layoutAxes();
    }

    updateGraph();
}

void GraphBasePlot::updateBorder()
{
    const int linePixels = borderPixels();
    if (linePixels == 0) {
        m_border->setRects({});
        return;
    }

    // The lines of device pixels at the view's edges
    const qreal dpr = devicePixelRatioF();
    const QSize size = viewport()->size();
    const qreal width = qRound(size.width() * dpr) / dpr;
    const qreal height = qRound(size.height() * dpr) / dpr;
    const qreal line = linePixels / dpr;

    m_border->setRects({
            QRectF(0, 0, width, line),
            QRectF(0, height - line, width, line),
            QRectF(0, 0, line, height),
            QRectF(width - line, 0, line, height),
    });
}

void GraphBasePlot::setXAxisLabels(const QVector<GraphAxisLabel> &labels)
{
    m_axes.setXAxisLabels(axesView(), labels);
}

void GraphBasePlot::updateBarsOutline()
{
    // A device pixel's outline
    const qreal width = 1 / devicePixelRatioF();

    for (auto item : { m_barsIn, m_barsOut, m_barsTotal }) {
        item->setOutlineWidth(width);
    }
}

void GraphBasePlot::setBarsRects(const GraphBarsRects &bars)
{
    m_barsIn->setRects(bars.in);
    m_barsOut->setRects(bars.out);
    m_barsTotal->setRects(bars.total);
}

int GraphBasePlot::barsBottom() const
{
    return m_axes.barsBottom(axesView());
}

GraphColumn GraphBasePlot::columnAt(qreal x, qreal width, const GraphPoint &point) const
{
    const GraphBits bits = visibleBits(point);

    return { point.unixTime, x, width, barHeight(bits.in), barHeight(bits.out),
        barHeight(bits.total) };
}

GraphColumnRects GraphBasePlot::columnRects(const GraphColumn &column) const
{
    // The smaller bar is in front of the bigger one: the bigger one is visible above it only
    const int frontHeight = qMin(column.inHeight, column.outHeight);
    const int backHeight = qMax(column.inHeight, column.outHeight);

    const QRectF frontRect = barRect(column, 0, frontHeight);
    const QRectF backRect = barRect(column, frontHeight, backHeight);

    // The total (in + out) is above the bigger one
    const int totalHeight = qMax(column.totalHeight, backHeight);
    const QRectF totalRect = barRect(column, backHeight, totalHeight);

    if (column.inHeight <= column.outHeight) {
        return { frontRect, backRect, totalRect };
    }

    return { backRect, frontRect, totalRect };
}

void GraphBasePlot::setBarsColor(GraphBarsItem *item, const QColor &color)
{
    item->setBrush(color);
    item->setOutlineBrush(color.darker(barOutlineDarker));
}

void GraphBasePlot::setupView()
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setFocusPolicy(Qt::NoFocus);
    setInteractive(false);

    viewport()->setAutoFillBackground(false);

    auto scene = new QGraphicsScene(this);
    scene->setItemIndexMethod(QGraphicsScene::NoIndex);

    setScene(scene);
}

void GraphBasePlot::setupItems()
{
    auto scene = this->scene();

    // Grid
    m_axes.setupGrid(scene);

    // Plot Area: Clips the graphs and the text speed
    m_plotArea = scene->addRect(QRectF(), Qt::NoPen);
    m_plotArea->setFlag(QGraphicsItem::ItemClipsChildrenToShape);

    // Bars: Scrolled together
    m_bars = createNoPenItem<QGraphicsRectItem>(m_plotArea);

    // Graph Inbound, Outbound, Total: The total is over the bars
    m_barsIn = new GraphBarsItem(m_bars);
    m_barsOut = new GraphBarsItem(m_bars);
    m_barsTotal = new GraphBarsItem(m_bars);

    // The scrolled bars aren't repainted
    for (auto item : { m_barsIn, m_barsOut, m_barsTotal }) {
        item->setCached(true);
    }

    // Axes
    m_axes.setupAxes(scene);

    // Border: Over all
    m_border = new GraphBarsItem();
    scene->addItem(m_border);

    m_axes.setTickLabelFont(font());
}

void GraphBasePlot::layoutAxes()
{
    m_axes.layout(axesView(), axisMargins(), m_valueUpper);

    updatePlotArea();
    updateBorder();
}

void GraphBasePlot::updatePlotArea()
{
    // Clip the bars at their bottom in device pixels
    QRectF plotRect = axisRect();
    plotRect.setBottom(barsBottom() / devicePixelRatioF());

    m_plotArea->setRect(plotRect);
}

GraphAxesView GraphBasePlot::axesView() const
{
    return { borderWidth(), borderPixels(), devicePixelRatioF(), viewport()->rect() };
}

int GraphBasePlot::borderPixels() const
{
    // Device pixels of the border's lines
    return (m_borderWidth > 0) ? qMax(qRound(m_borderWidth * devicePixelRatioF()), 1) : 0;
}

int GraphBasePlot::barHeight(quint64 bits) const
{
    if (bits == 0)
        return 0;

    // Values above the range are clipped anyway
    const double ratio = qMin(bits / m_valueUpper, 1.0);
    const int height = qRound(ratio * axisRect().height() * devicePixelRatioF());

    // At least a pixel for the small traffic
    return qMax(height, 1);
}

QRectF GraphBasePlot::barRect(const GraphColumn &column, int fromHeight, int toHeight) const
{
    // In device pixels: the adjacent bars have no gaps with a fractional scale
    const qreal dpr = devicePixelRatioF();
    const int bottom = barsBottom();

    return QRectF(column.x, (bottom - toHeight) / dpr, column.width, (toHeight - fromHeight) / dpr);
}
