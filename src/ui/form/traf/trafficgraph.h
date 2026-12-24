#ifndef TRAFFICGRAPH_H
#define TRAFFICGRAPH_H

#include <stat/statapp.h>

#include "trafficbasegraph.h"

class TrafListModel;

// The graph of the traffic list's periods
class TrafficGraph : public TrafficBaseGraph
{
    Q_OBJECT

public:
    explicit TrafficGraph(TrafListModel *trafListModel, QWidget *parent = nullptr);

    TrafListModel *trafListModel() const { return m_trafListModel; }

protected:
    TrafUnitType::TrafType trafType() const override;
    TrafUnitType::TrafUnit trafUnit() const override;

    int periodCount() const override;
    QVector<TrafTimeBytes> trafficPeriods(int first, int count) const override;

private:
    void setupModel();

    void onModelReset();

private:
    TrafUnitType::TrafType m_trafType = TrafUnitType::TrafHourly;

    StatApp m_app = { .appId = -1 };

    TrafListModel *m_trafListModel = nullptr;
};

#endif // TRAFFICGRAPH_H
