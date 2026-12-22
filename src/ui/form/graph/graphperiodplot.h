#ifndef GRAPHPERIODPLOT_H
#define GRAPHPERIODPLOT_H

#include <model/trafunittype.h>
#include <stat/trafbytes.h>

#include "graphbaseplot.h"

class QHelpEvent;

// The bars of the periods' traffic: the latest period at the right
class GraphPeriodPlot : public GraphBasePlot
{
    Q_OBJECT

public:
    explicit GraphPeriodPlot(QWidget *parent = nullptr);

    TrafUnitType::TrafUnit unit() const { return m_unitType.unit(); }
    void setUnit(TrafUnitType::TrafUnit v);

    TrafUnitType::TrafType type() const { return m_unitType.type(); }
    void setType(TrafUnitType::TrafType v);

    // The fully visible columns as laid out
    int columnCount() const { return m_columnCount; }

    // The visible columns of the view's width: the periods to set
    int maxColumnCount() const;

    // From the latest period
    void setPeriods(const QVector<TrafTimeBytes> &periods);

signals:
    void columnCountChanged(int count);

public slots:
    void replot();

protected:
    bool viewportEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

    QMargins axisMargins() const override;

    void updateGraph() override;

private:
    int columnPixels() const;
    int columnsRight() const;
    qreal columnX(int index) const;
    int fittingColumnCount() const;
    int drawnColumnCount() const;
    int columnIndexAt(qreal x) const;

    double targetValueUpper() const;
    double emptyValueUpper() const;

    void updateBars();

    void updateXAxisLabels();
    QVector<GraphAxisLabel> hourLabels(int count) const;
    QVector<GraphAxisLabel> dayLabels(int count) const;
    QVector<GraphAxisLabel> monthLabels(int count) const;
    QVector<GraphAxisLabel> totalLabels() const;
    void appendLatestLabel(QVector<GraphAxisLabel> &labels, const QString &text) const;
    qreal labelX(int index) const;
    int labelStep(std::initializer_list<int> steps, qreal labelWidth) const;
    qreal textWidth(const QString &text) const;
    qreal monthNamesWidth() const;

    void showToolTip(QHelpEvent *event);
    QString periodText(const TrafTimeBytes &period) const;

    static GraphPoint periodPoint(const TrafTimeBytes &period);
    static QDate periodDate(qint32 trafTime);

private:
    int m_columnCount = 0;

    TrafUnitType m_unitType;

    QVector<TrafTimeBytes> m_periods;
};

#endif // GRAPHPERIODPLOT_H
