#include "graphperiodplot.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <QHelpEvent>
#include <QLocale>
#include <QToolTip>
#include <QWheelEvent>
#include <QtMath>

#include <model/traflistmodel.h>
#include <util/dateutil.h>

namespace {

inline constexpr int columnWidth = 6; // pixels per period
inline constexpr int labelPadding = 6; // pixels between the minor labels

}

GraphPeriodPlot::GraphPeriodPlot(QWidget *parent) : GraphBasePlot(parent)
{
    setTotalVisible(true);
    setAxisLines(
            GraphTypes::axisLineMask(GraphSideLeft) | GraphTypes::axisLineMask(GraphSideBottom));
    setUnitFormat(FormatUtil::SizeTraditionalFormat);

    axes().setAmountUnit(true);
    axes().setXAxisLabelsVisible(true);
}

void GraphPeriodPlot::setUnit(TrafUnitType::TrafUnit v)
{
    m_unitType.setUnit(v);

    const int power = m_unitType.unitPower();
    if (axes().unitPower() == power)
        return;

    axes().setUnitPower(power);

    setAxesChanged(); // the tick labels are changed
}

void GraphPeriodPlot::setType(TrafUnitType::TrafType v)
{
    m_unitType.setType(v);
}

int GraphPeriodPlot::maxColumnCount() const
{
    const int widthPixels = qFloor(viewport()->width() * devicePixelRatioF());

    // Include the partially visible column
    return widthPixels / columnPixels() + 1;
}

void GraphPeriodPlot::setPeriods(const QVector<TrafTimeBytes> &periods)
{
    m_periods = periods;

    replot();
}

void GraphPeriodPlot::replot()
{
    setValueUpper(targetValueUpper());
    redraw();

    // The Y axis labels' width changes the fitting columns
    const int count = fittingColumnCount();
    if (m_columnCount == count)
        return;

    m_columnCount = count;

    setValueUpper(targetValueUpper());
    redraw();

    emit columnCountChanged(count);
}

bool GraphPeriodPlot::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        showToolTip(static_cast<QHelpEvent *>(event));
        return true;
    }

    return GraphBasePlot::viewportEvent(event);
}

void GraphPeriodPlot::wheelEvent(QWheelEvent *event)
{
    // The owner's scroll bar takes it
    event->ignore();
}

QMargins GraphPeriodPlot::axisMargins() const
{
    // The latest column and its label off the view's edge
    return { 0, 0, GraphAxes::axisPadding, 0 };
}

void GraphPeriodPlot::updateGraph()
{
    updateBars();
    updateXAxisLabels();
}

int GraphPeriodPlot::columnPixels() const
{
    // Device pixels per period: the columns have no gaps with a fractional scale
    return qMax(qRound(columnWidth * devicePixelRatioF()), 1);
}

int GraphPeriodPlot::columnsRight() const
{
    // In device pixels
    return qFloor((axisRect().left() + axisRect().width()) * devicePixelRatioF());
}

qreal GraphPeriodPlot::columnX(int index) const
{
    return (columnsRight() - (index + 1) * columnPixels()) / devicePixelRatioF();
}

int GraphPeriodPlot::fittingColumnCount() const
{
    const int left = qCeil(axisRect().left() * devicePixelRatioF());

    return qMax((columnsRight() - left) / columnPixels(), 0);
}

int GraphPeriodPlot::drawnColumnCount() const
{
    // The partially visible column is clipped by the plot area
    return qMin(int(m_periods.size()), m_columnCount + 1);
}

int GraphPeriodPlot::columnIndexAt(qreal x) const
{
    if (x < axisRect().left())
        return -1;

    const int offset = columnsRight() - 1 - qFloor(x * devicePixelRatioF());
    if (offset < 0)
        return -1;

    const int index = offset / columnPixels();

    return (index < drawnColumnCount()) ? index : -1;
}

double GraphPeriodPlot::targetValueUpper() const
{
    const int count = qMin(int(m_periods.size()), m_columnCount);

    quint64 bits = 0;
    for (int i = 0; i < count; ++i) {
        bits = qMax(bits, visibleMaxBits(periodPoint(m_periods.at(i))));
    }

    return ((bits > 0) ? double(bits) : emptyValueUpper()) * valueHeadroom;
}

double GraphPeriodPlot::emptyValueUpper() const
{
    // A unit, at least KB
    const int power = qMax(axes().unitPower(), 1);

    return FormatUtil::unitBits(power, unitFormat());
}

void GraphPeriodPlot::updateBars()
{
    updateBarsOutline();

    const qreal width = columnPixels() / devicePixelRatioF();
    const int count = drawnColumnCount();

    GraphBarsRects bars;

    for (int i = 0; i < count; ++i) {
        const GraphColumn column = columnAt(columnX(i), width, periodPoint(m_periods.at(i)));

        bars.append(columnRects(column));
    }

    setBarsRects(bars);
}

void GraphPeriodPlot::updateXAxisLabels()
{
    const int count = drawnColumnCount();

    switch (type()) {
    case TrafUnitType::TrafHourly:
        setXAxisLabels(hourLabels(count));
        break;
    case TrafUnitType::TrafDaily:
        setXAxisLabels(dayLabels(count));
        break;
    case TrafUnitType::TrafMonthly:
        setXAxisLabels(monthLabels(count));
        break;
    case TrafUnitType::TrafTotal:
        setXAxisLabels(totalLabels());
        break;
    }
}

QVector<GraphAxisLabel> GraphPeriodPlot::hourLabels(int count) const
{
    const int step = labelStep({ 1, 2, 3, 6, 12, 24 }, textWidth("00"));
    const QLocale locale;

    QVector<GraphAxisLabel> labels;

    // Ordered by x: from the oldest period
    for (int i = count; --i >= 0;) {
        const qint64 unixTime = DateUtil::toUnixTime(m_periods.at(i).trafTime);
        const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(unixTime);
        const int hour = dateTime.time().hour();

        if (hour == 0) {
            labels.append({ true, labelX(i), locale.toString(dateTime.date(), "d MMM") });
        } else if (hour % step == 0) {
            labels.append({ false, labelX(i), locale.toString(dateTime.time(), "HH") });
        } else if (i == 0) {
            appendLatestLabel(labels, locale.toString(dateTime.time(), "HH"));
        }
    }

    return labels;
}

QVector<GraphAxisLabel> GraphPeriodPlot::dayLabels(int count) const
{
    const int step = labelStep({ 1, 2, 3, 5, 10, 15, 31 }, textWidth("00"));
    const QLocale locale;

    QVector<GraphAxisLabel> labels;

    for (int i = count; --i >= 0;) {
        const QDate date = periodDate(m_periods.at(i).trafTime);
        const int day = date.day();

        if (day == 1) {
            labels.append({ true, labelX(i), locale.toString(date, "MMM") });
            continue;
        }

        // Not too close to the next month's label
        const bool isStepDay = ((day - 1) % step == 0);
        if (isStepDay && day + step <= date.daysInMonth() + 1) {
            labels.append({ false, labelX(i), QString::number(day) });
        } else if (i == 0) {
            appendLatestLabel(labels, QString::number(day));
        }
    }

    return labels;
}

QVector<GraphAxisLabel> GraphPeriodPlot::monthLabels(int count) const
{
    const int step = labelStep({ 1, 2, 3, 6, 12 }, monthNamesWidth());
    const QLocale locale;

    QVector<GraphAxisLabel> labels;

    for (int i = count; --i >= 0;) {
        const QDate date = periodDate(m_periods.at(i).trafTime);
        const int month = date.month();

        if (month == 1) {
            labels.append({ true, labelX(i), QString::number(date.year()) });
        } else if ((month - 1) % step == 0) {
            labels.append({ false, labelX(i), locale.toString(date, "MMM") });
        } else if (i == 0) {
            appendLatestLabel(labels, locale.toString(date, "MMM"));
        }
    }

    return labels;
}

QVector<GraphAxisLabel> GraphPeriodPlot::totalLabels() const
{
    if (m_periods.isEmpty() || m_columnCount == 0)
        return {};

    return { { true, labelX(0), m_unitType.formatTrafTime(m_periods.constFirst().trafTime) } };
}

void GraphPeriodPlot::appendLatestLabel(QVector<GraphAxisLabel> &labels, const QString &text) const
{
    // Kept within the axis' width, as laid out
    const qreal width = textWidth(text);
    const qreal right = axisRect().left() + axisRect().width();
    const qreal left = qMin(labelX(0) - width / 2, right - width);

    // Replaces the minor labels overlapping it, the axes hide it overlapping a major one
    int count = labels.size();
    for (; count > 0; --count) {
        const GraphAxisLabel &label = labels.at(count - 1);
        const qreal labelRight = label.x + textWidth(label.text) / 2 + labelPadding;

        if (label.major || labelRight <= left)
            break;
    }

    labels.resize(count);
    labels.append({ false, labelX(0), text });
}

qreal GraphPeriodPlot::labelX(int index) const
{
    // The column's center
    return columnX(index) + columnPixels() / devicePixelRatioF() / 2;
}

int GraphPeriodPlot::labelStep(std::initializer_list<int> steps, qreal labelWidth) const
{
    const qreal width = columnPixels() / devicePixelRatioF();
    const qreal minWidth = labelWidth + labelPadding;

    for (const int step : steps) {
        if (step * width >= minWidth)
            return step;
    }

    return *(steps.end() - 1);
}

qreal GraphPeriodPlot::textWidth(const QString &text) const
{
    return QFontMetricsF(axes().tickLabelFont()).horizontalAdvance(text);
}

qreal GraphPeriodPlot::monthNamesWidth() const
{
    const QLocale locale;

    qreal width = 0;
    for (int month = 1; month <= 12; ++month) {
        width = qMax(width, textWidth(locale.monthName(month, QLocale::ShortFormat)));
    }

    return width;
}

void GraphPeriodPlot::showToolTip(QHelpEvent *event)
{
    const int index = columnIndexAt(event->pos().x());
    if (index < 0) {
        QToolTip::hideText();
        return;
    }

    const qreal width = columnPixels() / devicePixelRatioF();
    const QRectF rect(columnX(index), axisRect().top(), width, axisRect().height());

    QToolTip::showText(
            event->globalPos(), periodText(m_periods.at(index)), viewport(), rect.toAlignedRect());
}

QString GraphPeriodPlot::periodText(const TrafTimeBytes &period) const
{
    const TrafBytes &bytes = period.bytes;

    const auto line = [&](TrafListColumn column, qint64 v) {
        return TrafListModel::columnName(column) + ": " + m_unitType.formatTrafUnit(v);
    };

    const QStringList lines = {
        m_unitType.formatTrafTime(period.trafTime),
        line(TrafListColumn::Download, bytes.inBytes),
        line(TrafListColumn::Upload, bytes.outBytes),
        line(TrafListColumn::Sum, bytes.inBytes + bytes.outBytes),
    };

    return lines.join('\n');
}

GraphPoint GraphPeriodPlot::periodPoint(const TrafTimeBytes &period)
{
    const TrafBytes &bytes = period.bytes;

    return { DateUtil::toUnixTime(period.trafTime), quint64(bytes.inBytes) * 8,
        quint64(bytes.outBytes) * 8 };
}

QDate GraphPeriodPlot::periodDate(qint32 trafTime)
{
    // The day's or month's period starts at the local date's midnight in UTC
    return DateUtil::dateTimeUTC(DateUtil::toUnixTime(trafTime)).date();
}
