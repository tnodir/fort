#ifndef TRAFUNITTYPE_H
#define TRAFUNITTYPE_H

#include <QObject>

class TrafUnitType : public QObject
{
    Q_GADGET

public:
    enum TrafUnit : qint8 {
        UnitAdaptive = 0,
        UnitBytes,
        UnitKB,
        UnitMB,
        UnitGB,
        UnitTB,
        UnitPB,
        UnitEB,
    };
    Q_ENUM(TrafUnit)

    enum TrafType : qint8 {
        TrafHourly = 0,
        TrafDaily,
        TrafMonthly,
        TrafTotal,
    };
    Q_ENUM(TrafType)

    TrafUnitType::TrafUnit unit() const { return m_unit; }
    void setUnit(TrafUnitType::TrafUnit unit) { m_unit = unit; }

    // -1: chosen by the value
    int unitPower() const { return m_unit - 1; }

    TrafUnitType::TrafType type() const { return m_type; }
    void setType(TrafUnitType::TrafType type) { m_type = type; }

    // The time of the type's period: its hour, else the local date's midnight in UTC
    qint32 trafTimeAt(qint64 unixTime) const;

    // Of the later period by the count, of the earlier one by a negative count
    qint32 addPeriods(qint32 trafTime, int count) const;

    QString formatTrafUnit(qint64 bytes) const;
    QString formatTrafTime(qint32 trafTime) const;

private:
    TrafUnit m_unit = UnitAdaptive;
    TrafType m_type = TrafHourly;
};

#endif // TRAFUNITTYPE_H
