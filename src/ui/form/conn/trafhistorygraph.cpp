#include "trafhistorygraph.h"

#include <QLineEdit>

#include <form/controls/controlutil.h>
#include <model/trafhistorymodel.h>

TrafHistoryGraph::TrafHistoryGraph(TrafHistoryModel *model, QWidget *parent) :
    TrafficBaseGraph(parent), m_model(model)
{
    setupName();
    setupModel();

    connect(&m_loadTimer, &QTimer::timeout, this, &TrafHistoryGraph::loadPeriods);
}

void TrafHistoryGraph::setCurrentRow(int row)
{
    m_row = row;
    m_outdated = true;

    updateName();

    // The model's reset and the quickly changed rows are read once
    m_loadTimer.startTrigger();
}

void TrafHistoryGraph::refreshTexts()
{
    updateName();
    reload();
}

void TrafHistoryGraph::showEvent(QShowEvent *event)
{
    TrafficBaseGraph::showEvent(event);

    // After the model's activation by the window's showing
    if (m_outdated) {
        m_loadTimer.startTrigger();
    }
}

TrafUnitType::TrafUnit TrafHistoryGraph::trafUnit() const
{
    return m_model->unit();
}

QVector<TrafTimeBytes> TrafHistoryGraph::trafficPeriods(int first, int count) const
{
    return m_periods.mid(first, count);
}

void TrafHistoryGraph::setupName()
{
    m_lineName = ControlUtil::createLineLabel();
    m_lineName->setObjectName("lineName");

    addTopWidget(m_lineName);
}

void TrafHistoryGraph::setupModel()
{
    // The unit and the programs' names
    connect(m_model, &TrafHistoryModel::dataChanged, this, &TrafHistoryGraph::refreshTexts);
}

void TrafHistoryGraph::updateName()
{
    const QString name = (m_row >= 0) ? m_model->rowText(m_row) : tr("All Traffic");

    // Keep the text's selection
    if (m_lineName->text() != name) {
        m_lineName->setText(name);
    }
}

void TrafHistoryGraph::loadPeriods()
{
    // The hidden graph's periods are read on its showing
    if (!isVisible())
        return;

    m_outdated = false;

    const auto trafType = m_model->trafType();
    const bool isSameType = (m_trafType == trafType);

    m_trafType = trafType;
    m_periods = m_model->trafficPeriods(m_row);

    // The rows are compared by the same shown periods
    resetPeriods(/*keepShown=*/isSameType);
}
