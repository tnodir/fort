#include "trafficbasegraph.h"

#include <QCoreApplication>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <form/controls/controlutil.h>
#include <form/graph/graphperiodplot.h>

TrafficBaseGraph::TrafficBaseGraph(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void TrafficBaseGraph::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);

    switch (event->type()) {
    case QEvent::PaletteChange:
        updateColors();
        break;
    case QEvent::FontChange:
        updateFont();
        break;
    default:
        break;
    }
}

void TrafficBaseGraph::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);

    reload(); // the hidden graph isn't reloaded
}

void TrafficBaseGraph::wheelEvent(QWheelEvent *event)
{
    QCoreApplication::sendEvent(m_scrollBar, event);
}

void TrafficBaseGraph::addTopWidget(QWidget *w)
{
    static_cast<QBoxLayout *>(layout())->insertWidget(0, w);
}

void TrafficBaseGraph::resetPeriods(bool keepShown)
{
    updateScrollRange(keepShown ? latestPeriod() : 0);
    reload();
}

void TrafficBaseGraph::reload()
{
    // The hidden graph is reloaded on its showing
    if (!isVisible())
        return;

    m_plot->setType(trafType());
    m_plot->setUnit(trafUnit());

    m_plot->setPeriods(trafficPeriods(latestPeriod(), m_plot->maxColumnCount()));
}

void TrafficBaseGraph::setupUi()
{
    setupPlot();
    setupScrollBar();

    auto layout = ControlUtil::createVLayoutByWidgets({ m_plot, m_scrollBar }, /*margin=*/0);

    this->setLayout(layout);
}

void TrafficBaseGraph::setupPlot()
{
    m_plot = new GraphPeriodPlot();

    updateColors();

    connect(m_plot, &GraphPeriodPlot::resized, this, &TrafficBaseGraph::reload);
    connect(m_plot, &GraphPeriodPlot::pixelRatioChanged, this, &TrafficBaseGraph::reload);
    connect(m_plot, &GraphPeriodPlot::columnCountChanged, this,
            &TrafficBaseGraph::onColumnCountChanged);
}

void TrafficBaseGraph::setupScrollBar()
{
    m_scrollBar = new QScrollBar(Qt::Horizontal);
    m_scrollBar->setRange(0, 0);
    m_scrollBar->setLayoutDirection(Qt::LeftToRight); // the latest period is always at the right

    connect(m_scrollBar, &QScrollBar::valueChanged, this, &TrafficBaseGraph::reload);
}

void TrafficBaseGraph::updateColors()
{
    m_plot->setPaletteColors(this->palette());
}

void TrafficBaseGraph::updateFont()
{
    m_plot->setTickLabelFont(this->font());

    reload();
}

void TrafficBaseGraph::onColumnCountChanged()
{
    const int period = latestPeriod();

    updateScrollRange(period);

    // More columns show the oldest periods from a later one
    if (latestPeriod() != period) {
        QMetaObject::invokeMethod(this, &TrafficBaseGraph::reload, Qt::QueuedConnection);
    }
}

void TrafficBaseGraph::updateScrollRange(int latestPeriod)
{
    const QSignalBlocker blocker(m_scrollBar);

    const int columnCount = m_plot->columnCount();
    const int max = qMax(periodCount() - columnCount, 0);

    m_scrollBar->setRange(0, max);
    m_scrollBar->setPageStep(qMax(columnCount, 1));
    m_scrollBar->setValue(max - qMin(latestPeriod, max));
}

int TrafficBaseGraph::latestPeriod() const
{
    return m_scrollBar->maximum() - m_scrollBar->value();
}
