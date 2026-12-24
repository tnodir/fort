#ifndef TRAFFICGRAPH_H
#define TRAFFICGRAPH_H

#include <QWidget>

#include <model/trafunittype.h>
#include <stat/statapp.h>

QT_FORWARD_DECLARE_CLASS(QScrollBar)

class GraphPeriodPlot;
class TrafListModel;

// The graph of the traffic list's periods, scrolled from the latest one
class TrafficGraph : public QWidget
{
    Q_OBJECT

public:
    explicit TrafficGraph(TrafListModel *trafListModel, QWidget *parent = nullptr);

    TrafListModel *trafListModel() const { return m_trafListModel; }

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void setupUi();
    void setupPlot();
    void setupScrollBar();
    void setupModel();

    void updateColors();
    void updateFont();

    void onModelReset();
    void onColumnCountChanged();

    void updateScrollRange(int latestRow);
    void reload();

    // The row of the latest shown period
    int latestRow() const;

private:
    TrafUnitType::TrafType m_trafType = TrafUnitType::TrafHourly;

    StatApp m_app = { .appId = -1 };

    TrafListModel *m_trafListModel = nullptr;
    GraphPeriodPlot *m_plot = nullptr;
    QScrollBar *m_scrollBar = nullptr;
};

#endif // TRAFFICGRAPH_H
