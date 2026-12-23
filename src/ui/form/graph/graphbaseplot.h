#ifndef GRAPHBASEPLOT_H
#define GRAPHBASEPLOT_H

#include <QGraphicsView>
#include <QVarLengthArray>

#include "graph_types.h"
#include "graphaxes.h"
#include "graphpoints.h"

class GraphBarsItem;

class QGraphicsRectItem;

// A point's bits of the visible graphs, else 0
struct GraphBits
{
    quint64 in = 0;
    quint64 out = 0;
    quint64 total = 0;
};

// A point's bars: in and out are overlapped
struct GraphColumn
{
    qint64 unixTime = 0;
    qreal x = 0;
    qreal width = 0;
    int inHeight = 0; // device pixels
    int outHeight = 0; // device pixels
    int totalHeight = 0; // device pixels: of in + out
};

struct GraphColumnRects
{
    QRectF in;
    QRectF out;
    QRectF total;
};

struct GraphBarsRects
{
    // Without the empty bars
    void append(const GraphColumnRects &rects);

    static void appendBar(QVector<QRectF> &rects, const QRectF &rect);

    QVector<QRectF> in;
    QVector<QRectF> out;
    QVector<QRectF> total;
};

// The axes, the grid, the border and the in/out/total bars of the points' columns
class GraphBasePlot : public QGraphicsView
{
    Q_OBJECT

public:
    using ColorArray = QVarLengthArray<QColor, GraphColorCount>;

    explicit GraphBasePlot(QWidget *parent = nullptr);

    bool totalVisible() const { return m_totalVisible; }
    void setTotalVisible(bool v);

    bool inVisible() const { return m_inVisible; }
    void setInVisible(bool v);

    bool outVisible() const { return m_outVisible; }
    void setOutVisible(bool v);

    int axisLines() const { return m_axes.axisLines(); }
    void setAxisLines(int v);

    bool axisTicksVisible() const { return m_axes.axisTicksVisible(); }
    void setAxisTicksVisible(bool v);

    bool gridVisible() const { return m_axes.gridVisible(); }
    void setGridVisible(bool v);

    bool yAxisLabelsVisible() const { return m_axes.yAxisLabelsVisible(); }
    void setYAxisLabelsVisible(bool v);

    int borderWidth() const { return m_borderWidth; }
    void setBorderWidth(int v);

    FormatUtil::SizeFormat unitFormat() const { return m_axes.unitFormat(); }
    void setUnitFormat(FormatUtil::SizeFormat v);

    virtual void setColors(const GraphBasePlot::ColorArray &colors);
    void setPaletteColors(const QPalette &palette);
    void setTickLabelFont(const QFont &font);

signals:
    void resized(QResizeEvent *event);
    void pixelRatioChanged();

protected:
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

    bool axesChanged() const { return m_axesChanged; }
    void setAxesChanged() { m_axesChanged = true; }
    bool takeAxesChanged();

    static constexpr qreal valueHeadroom = 1.1f; // the empty space above the highest bar

    GraphAxes &axes() { return m_axes; }
    const GraphAxes &axes() const { return m_axes; }
    const QRect &axisRect() const { return m_axes.axisRect(); }

    QGraphicsRectItem *plotArea() const { return m_plotArea; }
    QGraphicsRectItem *bars() const { return m_bars; }
    GraphBarsItem *barsIn() const { return m_barsIn; }
    GraphBarsItem *barsOut() const { return m_barsOut; }
    GraphBarsItem *barsTotal() const { return m_barsTotal; }

    virtual void updateItemsVisible() { }

    double valueUpper() const { return m_valueUpper; }
    void setValueUpper(double v);

    GraphBits visibleBits(const GraphPoint &point) const;
    quint64 visibleMaxBits(const GraphPoint &point) const;

    void redraw();

    virtual QMargins axisMargins() const { return {}; }
    virtual void updateGraph() = 0;

    void updateBorder();

    void setXAxisLabels(const QVector<GraphAxisLabel> &labels);

    virtual void updateBarsOutline();
    void setBarsRects(const GraphBarsRects &bars);

    int barsBottom() const;
    GraphColumn columnAt(qreal x, qreal width, const GraphPoint &point) const;
    GraphColumnRects columnRects(const GraphColumn &column) const;

    static void setBarsColor(GraphBarsItem *item, const QColor &color);

private:
    void setupView();
    void setupItems();

    void layoutAxes();

    void updatePlotArea();
    GraphAxesView axesView() const;
    int borderPixels() const;

    int barHeight(quint64 bits) const;
    QRectF barRect(const GraphColumn &column, int fromHeight, int toHeight) const;

private:
    bool m_axesChanged : 1 = true;
    bool m_totalVisible : 1 = false;
    bool m_inVisible : 1 = true;
    bool m_outVisible : 1 = true;

    int m_borderWidth = 0; // pixels

    double m_valueUpper = 5; // shown

    QGraphicsRectItem *m_plotArea = nullptr;
    QGraphicsRectItem *m_bars = nullptr;
    GraphBarsItem *m_barsIn = nullptr;
    GraphBarsItem *m_barsOut = nullptr;
    GraphBarsItem *m_barsTotal = nullptr;
    GraphBarsItem *m_border = nullptr;

    GraphAxes m_axes;
};

#endif // GRAPHBASEPLOT_H
