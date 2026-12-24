#include "trafficgraph.h"

#include <model/traflistmodel.h>

TrafficGraph::TrafficGraph(TrafListModel *trafListModel, QWidget *parent) :
    TrafficBaseGraph(parent), m_trafListModel(trafListModel)
{
    setupModel();
}

TrafUnitType::TrafType TrafficGraph::trafType() const
{
    return m_trafListModel->type();
}

TrafUnitType::TrafUnit TrafficGraph::trafUnit() const
{
    return m_trafListModel->unit();
}

int TrafficGraph::periodCount() const
{
    return m_trafListModel->rowCount();
}

QVector<TrafTimeBytes> TrafficGraph::trafficPeriods(int first, int count) const
{
    return m_trafListModel->trafficPeriods(first, count);
}

void TrafficGraph::setupModel()
{
    connect(m_trafListModel, &TrafListModel::modelReset, this, &TrafficGraph::onModelReset);
    connect(m_trafListModel, &TrafListModel::dataChanged, this, &TrafficGraph::reload);
}

void TrafficGraph::onModelReset()
{
    const auto trafType = m_trafListModel->type();
    const StatApp app = m_trafListModel->app();

    const bool isRefresh = (trafType == m_trafType && app == m_app);

    m_trafType = trafType;
    m_app = app;

    resetPeriods(/*keepShown=*/isRefresh);
}
