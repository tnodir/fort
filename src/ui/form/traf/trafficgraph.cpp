#include "trafficgraph.h"

#include <QCoreApplication>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <form/controls/controlutil.h>
#include <form/graph/graphperiodplot.h>
#include <model/traflistmodel.h>

namespace {

// The bars' colors: as the graph's default ones
inline constexpr QRgb inColor = qRgb(52, 196, 84);
inline constexpr QRgb outColor = qRgb(235, 71, 63);
inline constexpr QRgb totalColor = qRgb(245, 184, 0);

}

TrafficGraph::TrafficGraph(TrafListModel *trafListModel, QWidget *parent) :
    QWidget(parent), m_trafListModel(trafListModel)
{
    setupUi();
    setupModel();
}

void TrafficGraph::changeEvent(QEvent *event)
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

void TrafficGraph::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);

    reload(); // the hidden graph isn't reloaded
}

void TrafficGraph::wheelEvent(QWheelEvent *event)
{
    QCoreApplication::sendEvent(m_scrollBar, event);
}

void TrafficGraph::setupUi()
{
    setupPlot();
    setupScrollBar();

    auto layout = ControlUtil::createVLayoutByWidgets({ m_plot, m_scrollBar }, /*margin=*/0);

    this->setLayout(layout);
}

void TrafficGraph::setupPlot()
{
    m_plot = new GraphPeriodPlot();

    updateColors();

    connect(m_plot, &GraphPeriodPlot::resized, this, &TrafficGraph::reload);
    connect(m_plot, &GraphPeriodPlot::pixelRatioChanged, this, &TrafficGraph::reload);
    connect(m_plot, &GraphPeriodPlot::columnCountChanged, this,
            &TrafficGraph::onColumnCountChanged);
}

void TrafficGraph::setupScrollBar()
{
    m_scrollBar = new QScrollBar(Qt::Horizontal);
    m_scrollBar->setRange(0, 0);
    m_scrollBar->setLayoutDirection(Qt::LeftToRight); // the latest period is always at the right

    connect(m_scrollBar, &QScrollBar::valueChanged, this, &TrafficGraph::reload);
}

void TrafficGraph::setupModel()
{
    connect(m_trafListModel, &TrafListModel::modelReset, this, &TrafficGraph::onModelReset);
    connect(m_trafListModel, &TrafListModel::dataChanged, this, &TrafficGraph::reload);
}

void TrafficGraph::updateColors()
{
    const QPalette &palette = this->palette();
    const QColor axisColor = palette.color(QPalette::Mid);
    const QColor textColor = palette.color(QPalette::Text);

    GraphBasePlot::ColorArray colors(GraphColorCount);
    colors[GraphColorBg] = palette.color(QPalette::Base);
    colors[GraphColorBorder] = axisColor;
    colors[GraphColorIn] = QColor(inColor);
    colors[GraphColorOut] = QColor(outColor);
    colors[GraphColorTotal] = QColor(totalColor);
    colors[GraphColorAxis] = axisColor;
    colors[GraphColorTickLabel] = textColor;
    colors[GraphColorSpeedLabel] = textColor;
    colors[GraphColorGrid] = palette.color(QPalette::Midlight);

    m_plot->setColors(colors);
}

void TrafficGraph::updateFont()
{
    m_plot->setTickLabelFont(this->font());

    reload();
}

void TrafficGraph::onModelReset()
{
    const auto trafType = m_trafListModel->type();
    const qint64 appId = m_trafListModel->appId();

    // Refresh keeps the shown periods, else the latest ones are shown
    const bool isRefresh = (trafType == m_trafType && appId == m_appId);

    m_trafType = trafType;
    m_appId = appId;

    updateScrollRange(isRefresh ? latestRow() : 0);
    reload();
}

void TrafficGraph::onColumnCountChanged()
{
    const int row = latestRow();

    updateScrollRange(row);

    // More columns show the oldest periods from a later row
    if (latestRow() != row) {
        QMetaObject::invokeMethod(this, &TrafficGraph::reload, Qt::QueuedConnection);
    }
}

void TrafficGraph::updateScrollRange(int latestRow)
{
    const QSignalBlocker blocker(m_scrollBar);

    const int columnCount = m_plot->columnCount();
    const int max = qMax(m_trafListModel->rowCount() - columnCount, 0);

    m_scrollBar->setRange(0, max);
    m_scrollBar->setPageStep(qMax(columnCount, 1));
    m_scrollBar->setValue(max - qMin(latestRow, max));
}

void TrafficGraph::reload()
{
    // The hidden graph is reloaded on its showing
    if (!isVisible())
        return;

    m_plot->setType(m_trafListModel->type());
    m_plot->setUnit(m_trafListModel->unit());

    m_plot->setPeriods(m_trafListModel->trafficPeriods(latestRow(), m_plot->maxColumnCount()));
}

int TrafficGraph::latestRow() const
{
    return m_scrollBar->maximum() - m_scrollBar->value();
}
