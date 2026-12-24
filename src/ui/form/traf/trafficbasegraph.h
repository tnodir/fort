#ifndef TRAFFICBASEGRAPH_H
#define TRAFFICBASEGRAPH_H

#include <QWidget>

#include <model/trafunittype.h>
#include <stat/trafbytes.h>

QT_FORWARD_DECLARE_CLASS(QScrollBar)

class GraphPeriodPlot;

// The graph of the traffic's periods, scrolled from the latest one
class TrafficBaseGraph : public QWidget
{
    Q_OBJECT

public:
    explicit TrafficBaseGraph(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

    virtual TrafUnitType::TrafType trafType() const = 0;
    virtual TrafUnitType::TrafUnit trafUnit() const = 0;

    // The periods are counted from the latest one
    virtual int periodCount() const = 0;
    virtual QVector<TrafTimeBytes> trafficPeriods(int first, int count) const = 0;

    void addTopWidget(QWidget *w);

    // The periods are changed: keep the shown ones, else show the latest ones
    void resetPeriods(bool keepShown);

    void reload();

private:
    void setupUi();
    void setupPlot();
    void setupScrollBar();

    void updateColors();
    void updateFont();

    void onColumnCountChanged();

    void updateScrollRange(int latestPeriod);

    // The latest shown period
    int latestPeriod() const;

private:
    GraphPeriodPlot *m_plot = nullptr;
    QScrollBar *m_scrollBar = nullptr;
};

#endif // TRAFFICBASEGRAPH_H
