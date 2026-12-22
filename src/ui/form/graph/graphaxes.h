#ifndef GRAPHAXES_H
#define GRAPHAXES_H

#include <QColor>
#include <QFont>
#include <QMargins>
#include <QRect>

#include "axisticker.h"
#include "graph_types.h"

class QGraphicsItem;
class QGraphicsPathItem;
class QGraphicsRectItem;
class QGraphicsScene;
class QGraphicsSimpleTextItem;

// The view's geometry the axes are laid out in
struct GraphAxesView
{
    int borderWidth = 0; // pixels
    int borderPixels = 0; // device pixels
    qreal dpr = 1;
    QRect rect;
};

// A label of the X axis, centered at its x
struct GraphAxisLabel
{
    bool major = false; // a minor label overlapping a major one is hidden
    qreal x = 0;
    QString text;
};

// The axes' lines and ticks, the grid and the axes' labels around the plot area
class GraphAxes
{
public:
    static constexpr int axisPadding = 2;

    int axisLines() const { return m_axisLines; }
    void setAxisLines(int v) { m_axisLines = v; }

    bool hasAxisLine(GraphSide side) const
    {
        return (m_axisLines & GraphTypes::axisLineMask(side)) != 0;
    }

    bool axisTicksVisible() const { return m_axisTicksVisible; }
    void setAxisTicksVisible(bool v) { m_axisTicksVisible = v; }

    bool gridVisible() const { return m_gridVisible; }
    void setGridVisible(bool v);

    bool yAxisLabelsVisible() const { return m_yAxisLabelsVisible; }
    void setYAxisLabelsVisible(bool v);

    // A row of the labels below the X axis line
    bool xAxisLabelsVisible() const { return m_xAxisLabelsVisible; }
    void setXAxisLabelsVisible(bool v);

    FormatUtil::SizeFormat unitFormat() const { return m_ticker.unitFormat(); }
    void setUnitFormat(FormatUtil::SizeFormat v) { m_ticker.setUnitFormat(v); }

    bool amountUnit() const { return m_ticker.amount(); }
    void setAmountUnit(bool v) { m_ticker.setAmount(v); }

    int unitPower() const { return m_ticker.unitPower(); }
    void setUnitPower(int v) { m_ticker.setUnitPower(v); }

    // As laid out
    const QRect &axisRect() const { return m_axisRect; }

    void setVisible(bool v);

    void setColors(const QColor &gridColor, const QColor &axisColor, const QColor &tickLabelColor);
    const QFont &tickLabelFont() const { return m_tickLabelFont; }
    void setTickLabelFont(const QFont &font);

    // The grid is below the graphs, the axes are above them
    void setupGrid(QGraphicsScene *scene);
    void setupAxes(QGraphicsScene *scene);

    void layout(const GraphAxesView &view, const QMargins &margins, double valueUpper);

    // After the layout: the labels are ordered by their x
    void setXAxisLabels(const GraphAxesView &view, const QVector<GraphAxisLabel> &labels);

    // In device pixels
    int barsBottom(const GraphAxesView &view) const;

private:
    void updateItemsVisible();

    void setupTickLabelStyle(QGraphicsSimpleTextItem *label) const;
    void updateTickLabelsStyle();

    int setupLabels(QList<QGraphicsSimpleTextItem *> &labels, QGraphicsItem *parent,
            const QStringList &texts);
    QVector<QRectF> xAxisLabelRects(
            const GraphAxesView &view, const QVector<GraphAxisLabel> &labels) const;
    bool isXAxisPointInside(const GraphAxisLabel &label) const;
    bool isXAxisLabelVisible(const GraphAxisLabel &label, const QRectF &rect,
            const QVector<QRectF> &majorRects) const;
    QRect axisRect(const GraphAxesView &view, int tickLabelsWidth) const;
    double minTickStep(const GraphAxesView &view, double valueUpper) const;
    int axisLineWidth(GraphSide side, int marginWidth) const;
    int bottomMargin() const;
    int xAxisLabelsHeight() const;
    int axisTickLength() const;
    int unitLabelWidth() const;
    int yAxisLabelsWidth(int tickLabelsWidth) const;

    void updateGrid(const QVector<int> &tickYs);
    void updateLines(
            const GraphAxesView &view, const QVector<int> &tickYs, const QVector<int> &subTickYs);
    void updateTickLabels(const GraphAxesView &view, const QVector<int> &tickYs);
    void updateUnitLabel(const GraphAxesView &view);

    int valueToPixel(double value, double valueUpper) const;
    QVector<int> valuesToPixels(const QVector<double> &values, double valueUpper) const;

private:
    bool m_visible : 1 = true;
    bool m_axisTicksVisible : 1 = false;
    bool m_gridVisible : 1 = true;
    bool m_yAxisLabelsVisible : 1 = true;
    bool m_xAxisLabelsVisible : 1 = false;

    quint8 m_axisLines = GraphTypes::axisLineMask(GraphSideLeft);

    QGraphicsPathItem *m_grid = nullptr;
    QGraphicsPathItem *m_lines = nullptr;
    QGraphicsRectItem *m_yAxisLabels = nullptr;
    QGraphicsSimpleTextItem *m_unitLabel = nullptr;
    QGraphicsRectItem *m_xAxisLabels = nullptr;

    QRect m_axisRect;
    QMargins m_margins; // of the axis rectangle: as laid out

    QColor m_tickLabelColor;
    QFont m_tickLabelFont;

    AxisTicker m_ticker;

    QList<QGraphicsSimpleTextItem *> m_tickLabels;
    QList<QGraphicsSimpleTextItem *> m_xLabels;
};

#endif // GRAPHAXES_H
