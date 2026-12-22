#ifndef AXISTICKER_H
#define AXISTICKER_H

#include <QStringList>
#include <QVector>

#include <util/formatutil.h>

struct AxisTicks
{
    QVector<double> ticks;
    QVector<double> subTicks;
    QStringList labels; // in the unit
    QString unit;
};

class AxisTicker
{
public:
    explicit AxisTicker() = default;

    FormatUtil::SizeFormat unitFormat() const { return m_unitFormat; }
    void setUnitFormat(FormatUtil::SizeFormat v) { m_unitFormat = v; }

    // The labels are of the amounts, not of the speeds: their unit is without "/s"
    bool amount() const { return m_amount; }
    void setAmount(bool v) { m_amount = v; }

    // The labels' unit: -1 is chosen by the last tick
    int unitPower() const { return m_unitPower; }
    void setUnitPower(int v) { m_unitPower = v; }

    // Generates the ticks of the [0, rangeUpper] range, their step isn't less than minTickStep
    void generate(double rangeUpper, double minTickStep, AxisTicks &axisTicks) const;

private:
    static double getTickStep(double rangeSize, double minTickStep);

    void setupLabels(double tickStep, AxisTicks &axisTicks) const;

    int getLabelPower(double lastTick) const;
    int getLabelPrecision(double unitTickStep) const;

private:
    bool m_amount = false;

    qint8 m_unitPower = -1;

    FormatUtil::SizeFormat m_unitFormat = FormatUtil::SpeedTraditionalFormat;
};

#endif // AXISTICKER_H
