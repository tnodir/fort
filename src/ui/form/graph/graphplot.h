#ifndef GRAPHPLOT_H
#define GRAPHPLOT_H

#include <QTimer>

#include "graphanimation.h"
#include "graphbaseplot.h"
#include "graphpoints.h"

class GraphLineItem;
class GraphSpeedItem;

struct GraphLinePoints
{
    QVector<QPointF> in;
    QVector<QPointF> out;
    QVector<QPointF> total;
};

// The live graph of the seconds' speeds, scrolled to the current time
class GraphPlot : public GraphBasePlot
{
    Q_OBJECT

public:
    explicit GraphPlot(QWidget *parent = nullptr);

    bool mousePressed() const { return m_mousePressed; }
    bool mouseDragging() const { return m_mouseDragging; }

    bool graphVisible() const { return m_graphVisible; }
    void setGraphVisible(bool v);

    int maxSeconds() const { return m_maxSeconds; }
    void setMaxSeconds(int v) { m_maxSeconds = v; }

    GraphType graphType() const { return m_graphType; }
    void setGraphType(GraphType v);

    bool isLine() const { return m_graphType == GraphTypeLine; }

    int barWidth() const { return m_barWidth; }
    void setBarWidth(int v) { m_barWidth = v; }

    qint64 fixedValueMax() const { return m_fixedValueMax; }
    void setFixedValueMax(qint64 v) { m_fixedValueMax = v; }

    bool animated() const { return m_animated; }
    void setAnimated(bool v);

    // -1: chosen by the speed
    int speedPower() const { return m_speedPower; }
    void setSpeedPower(int v) { m_speedPower = v; }

    // -1: chosen by the speed
    int speedPrecision() const { return m_speedPrecision; }
    void setSpeedPrecision(int v) { m_speedPrecision = v; }

    QString formatSpeed(qint64 bitsPerSecond) const;

    bool speedVisible() const;
    void setSpeedVisible(bool v);

    GraphSide speedPosition() const { return m_speedPosition; }
    void setSpeedPosition(GraphSide v);

    bool speedInside() const { return m_speedInside; }
    void setSpeedInside(bool v);

    void setSpeedSwapped(bool v);

    void setSpeedText(const QString &inText, const QString &outText);

    // Before the text speed, or alone without it
    bool flagVisible() const { return m_flagVisible; }
    void setFlagVisible(bool v);

    // No flag for an empty path
    void setFlagIconPath(const QString &iconPath);

    GraphPoint pointAt(qint64 unixTime) const;

    void setColors(const GraphBasePlot::ColorArray &colors) override;
    void setSpeedLabelFont(const QFont &font);

    void addPoint(const GraphPoint &point);
    void setPoints(const GraphPoints &points) { m_points = points; }

    // The second drawn at the view's position
    qint64 unixTimeAt(int x) const;
    bool isTimeShown(qint64 unixTime) const { return unixTime >= keyLower(); }

    void cancelMousePressAndDragging();

signals:
    void mouseDoubleClick(QMouseEvent *event);
    void mouseRightClick(QMouseEvent *event);
    void mouseDragBegin(QMouseEvent *event);
    void mouseDragMove(QMouseEvent *event);
    void mouseDragEnd(QMouseEvent *event);

public slots:
    void replot();

protected:
    void hideEvent(QHideEvent *event) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

    void updateItemsVisible() override;

    QMargins axisMargins() const override { return speedMargins(); }
    void updateGraph() override;

    void updateBarsOutline() override;

private:
    bool checkMouseHasMoved(QMouseEvent *event);

    void setupItems();
    void setupScrollTimer();
    void setupRisingAnimation();
    void setupScaleAnimation();

    void updateGraphItemsVisible();
    void stopGraphAnimations();

    void updateLinesVisible();

    int secondPixels() const;
    int lastSecondLeft() const;
    int keyRangeSize() const;
    qint64 keyLower() const;

    quint64 maxBits(qint64 keyLower) const;
    double targetValueUpper(quint64 bits) const;
    void animateValueUpper(double v);
    void updateScale(double value);

    void redrawText();

    void layoutText();

    void startRising(qint64 unixTime);
    void updateBars();
    void updateRisingBars();
    void updateLines(const QVector<GraphColumn> &columns);
    void appendLineStart(GraphLinePoints &points, const QVector<GraphColumn> &columns) const;
    void appendLineEnd(GraphLinePoints &points, const QVector<GraphColumn> &columns) const;
    void appendLinePoints(GraphLinePoints &points, const GraphColumn &column) const;
    void updateScroll();
    void updateSpeedBox();
    bool isSpeedRows() const;
    bool isSpeedOutside() const;
    QMargins speedMargins() const;
    QPointF speedBoxPos(const QSizeF &size) const;

    QVector<GraphColumn> visibleColumns(qint64 keyLower) const;
    QPointF linePoint(const GraphColumn &column, int height) const;

private:
    bool m_graphVisible : 1 = true;
    bool m_mousePressed : 1 = false;
    bool m_mouseDragging : 1 = false;
    bool m_mouseHasMoved : 1 = false;
    bool m_animated : 1 = false;
    bool m_barsEmpty : 1 = true;
    bool m_flagVisible : 1 = false;
    bool m_speedInside : 1 = true;

    GraphType m_graphType = GraphTypeColumn;
    GraphSide m_speedPosition = GraphSideTop;

    qint8 m_speedPower = -1;
    qint8 m_speedPrecision = -1;

    int m_maxSeconds = 500;
    int m_barWidth = 5; // pixels per second

    double m_valueTarget = 5;

    qint64 m_fixedValueMax = 0;
    qint64 m_risingTime = 0;

    GraphBarsItem *m_risingIn = nullptr;
    GraphBarsItem *m_risingOut = nullptr;
    GraphBarsItem *m_risingTotal = nullptr;
    GraphLineItem *m_lineTotal = nullptr;
    GraphLineItem *m_fillIn = nullptr;
    GraphLineItem *m_fillOut = nullptr;
    GraphLineItem *m_lineIn = nullptr;
    GraphLineItem *m_lineOut = nullptr;
    GraphSpeedItem *m_speedBox = nullptr;

    QPoint m_mousePressPos;

    GraphColumn m_risingColumn;
    GraphBarsRects m_risingNeighbors;

    QTimer m_scrollTimer;
    GraphAnimation m_risingAnimation;
    GraphAnimation m_scaleAnimation;

    GraphPoints m_points;
};

#endif // GRAPHPLOT_H
