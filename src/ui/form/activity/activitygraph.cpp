#include "activitygraph.h"

#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QToolTip>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/graph/graphplot.h>
#include <model/activityhistory.h>
#include <model/activitytreemodel.h>
#include <util/dateutil.h>

namespace {

inline constexpr int minShownSeconds = 300;

}

ActivityGraph::ActivityGraph(ActivityTreeModel *model, QWidget *parent) :
    QWidget(parent), m_model(model)
{
    setupUi();

    connect(&m_updateTimer, &QTimer::timeout, this, &ActivityGraph::updateGraph);
}

void ActivityGraph::retranslateUi()
{
    updateGraph();
}

void ActivityGraph::setCurrentIndex(const QModelIndex &index)
{
    m_index = index.siblingAtColumn(int(ActivityColumn::Program));

    updateGraph();
}

bool ActivityGraph::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        showToolTip(static_cast<QHelpEvent *>(event));
        return true;
    }

    return QWidget::eventFilter(watched, event);
}

void ActivityGraph::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);

    switch (event->type()) {
    case QEvent::PaletteChange:
        m_plot->setPaletteColors(this->palette());
        break;
    case QEvent::FontChange:
        m_plot->setTickLabelFont(this->font());
        updateGraph();
        break;
    default:
        break;
    }
}

void ActivityGraph::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);

    updateGraph(); // the hidden graph isn't updated
    m_updateTimer.startSeconds();
}

void ActivityGraph::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);

    m_updateTimer.stop();
}

void ActivityGraph::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);

    // Shown again by its dock's tab
    if (m_outdated) {
        m_outdated = false;
        QMetaObject::invokeMethod(this, &ActivityGraph::updateGraph, Qt::QueuedConnection);
    }
}

void ActivityGraph::setupUi()
{
    m_lineName = ControlUtil::createLineLabel();
    m_lineName->setObjectName("lineName");

    m_labelPeak = ControlUtil::createLabel();
    m_labelPeak->setObjectName("labelPeak");

    setupPlot();

    auto captionLayout = ControlUtil::createHLayout();
    captionLayout->addWidget(m_lineName, 1);
    captionLayout->addWidget(m_labelPeak);

    auto layout = ControlUtil::createVLayout(/*margin=*/0);
    layout->addLayout(captionLayout);
    layout->addWidget(m_plot, 1);

    this->setLayout(layout);
}

void ActivityGraph::setupPlot()
{
    m_plot = new GraphPlot();
    m_plot->setObjectName("plot");
    m_plot->setMinimumHeight(60);
    m_plot->setGraphType(GraphTypeLine);
    m_plot->setAnimated(true);
    m_plot->setSpeedVisible(false);
    m_plot->setMaxSeconds(ActivityHistory::maxSeconds);
    m_plot->setAxisLines(
            GraphTypes::axisLineMask(GraphSideLeft) | GraphTypes::axisLineMask(GraphSideBottom));
    m_plot->setPaletteColors(this->palette());

    m_plot->viewport()->installEventFilter(this);

    connect(m_plot, &GraphPlot::resized, this, &ActivityGraph::updateGraph);
    connect(m_plot, &GraphPlot::pixelRatioChanged, this, &ActivityGraph::updateGraph);
}

void ActivityGraph::updateGraph()
{
    // A docked window in a hidden tab is still isVisible()
    m_outdated = visibleRegion().isEmpty();
    if (m_outdated)
        return;

    const GraphPoints points = m_model->historyPoints(m_index, DateUtil::getUnixTime());

    m_plot->setBarWidth(qMax(m_plot->width() / minShownSeconds, 1));
    m_plot->setPoints(points);
    m_plot->replot();

    updateName();
    updatePeak(points);
}

void ActivityGraph::updateName()
{
    const QString name = m_index.isValid() ? m_index.data().toString() : tr("All Traffic");

    // Keep the text's selection
    if (m_lineName->text() != name) {
        m_lineName->setText(name);
    }
}

void ActivityGraph::updatePeak(const GraphPoints &points)
{
    GraphPoint peak;

    for (const GraphPoint &point : points) {
        if (m_plot->isTimeShown(point.unixTime)) {
            peak.inBits = qMax(peak.inBits, point.inBits);
            peak.outBits = qMax(peak.outBits, point.outBits);
        }
    }

    m_labelPeak->setText(tr("Peak: In %1, Out %2")
                    .arg(m_plot->formatSpeed(qint64(peak.inBits)),
                            m_plot->formatSpeed(qint64(peak.outBits))));
}

void ActivityGraph::showToolTip(QHelpEvent *event)
{
    const int x = event->pos().x();
    const GraphPoint point = m_plot->pointAt(m_plot->unixTimeAt(x));

    if (point.unixTime == 0 || !m_plot->isTimeShown(point.unixTime)) {
        QToolTip::hideText();
        return;
    }

    const auto line = [&](ActivityColumn column, quint64 bits) {
        return ActivityTreeModel::columnName(column) + ": " + m_plot->formatSpeed(qint64(bits));
    };

    const QStringList lines = {
        DateUtil::formatTime(point.unixTime),
        line(ActivityColumn::DownloadSpeed, point.inBits),
        line(ActivityColumn::UploadSpeed, point.outBits),
    };

    QToolTip::showText(event->globalPos(), lines.join('\n'), m_plot->viewport(),
            QRect(x, 0, 1, m_plot->height()));
}
