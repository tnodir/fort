#include "axisticker.h"

#include <QtMath>

namespace {

inline constexpr int tickCount = 5;
inline constexpr int tickStepBase = 2;

}

void AxisTicker::generate(double rangeUpper, double minTickStep, AxisTicks &axisTicks) const
{
    axisTicks = {};

    if (rangeUpper <= 0)
        return;

    const double tickStep = getTickStep(rangeUpper, minTickStep);
    const double subTickStep = tickStep / 2; // one sub tick between ticks
    const int lastStep = qFloor(rangeUpper / tickStep);

    for (int step = 0; step <= lastStep; ++step) {
        const double tick = step * tickStep;

        axisTicks.ticks.append(tick);

        const double subTick = tick + subTickStep;
        if (subTick <= rangeUpper) {
            axisTicks.subTicks.append(subTick);
        }
    }

    setupLabels(tickStep, axisTicks);
}

double AxisTicker::getTickStep(double rangeSize, double minTickStep)
{
    const double exactStep = rangeSize / tickCount;

    double step = qPow(tickStepBase, qFloor(qLn(exactStep) / qLn(tickStepBase) + 0.5));

    // Fewer ticks in a low view: up to one step for the whole range
    while (step < minTickStep && step < rangeSize) {
        step *= tickStepBase;
    }

    return step;
}

void AxisTicker::setupLabels(double tickStep, AxisTicks &axisTicks) const
{
    const int power = getLabelPower(axisTicks.ticks.constLast());

    const int precision = getLabelPrecision(FormatUtil::speedInUnit(tickStep, power, m_unitFormat));

    for (const double tick : std::as_const(axisTicks.ticks)) {
        axisTicks.labels.append(FormatUtil::formatSpeedValue(tick, power, precision, m_unitFormat));
    }

    axisTicks.unit = m_amount ? FormatUtil::formatPowerUnit(power, m_unitFormat)
                              : FormatUtil::formatSpeedUnit(power, m_unitFormat);
}

int AxisTicker::getLabelPower(double lastTick) const
{
    if (m_unitPower >= 0)
        return m_unitPower;

    // The common unit of the labels is by the last tick
    return FormatUtil::getSpeedPower(qint64(lastTick), m_unitFormat);
}

int AxisTicker::getLabelPrecision(double unitTickStep) const
{
    // Show 2 significant digits of the step
    const int decimalPrecision = qMax(1 - qFloor(std::log10(unitTickStep)), 0);

    if (m_unitFormat & FormatUtil::SizeBase1000)
        return decimalPrecision;

    // The step is a power of 2 in bits: show its binary fraction exactly, a small step of a fixed
    // unit by 3 significant digits
    return qMin(qMax(qCeil(-std::log2(unitTickStep)), 0), decimalPrecision + 1);
}
