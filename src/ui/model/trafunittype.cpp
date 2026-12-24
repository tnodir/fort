#include "trafunittype.h"

#include <util/dateutil.h>
#include <util/formatutil.h>

qint32 TrafUnitType::trafTimeAt(qint64 unixTime) const
{
    switch (type()) {
    case TrafUnitType::TrafDaily:
        return DateUtil::getUnixDay(unixTime);
    case TrafUnitType::TrafMonthly:
        return DateUtil::getUnixMonth(unixTime);
    default:
        return DateUtil::getUnixHour(unixTime);
    }
}

qint32 TrafUnitType::addPeriods(qint32 trafTime, int count) const
{
    switch (type()) {
    case TrafUnitType::TrafHourly:
        return trafTime + count;
    case TrafUnitType::TrafDaily:
        return trafTime + count * 24;
    case TrafUnitType::TrafMonthly:
        return DateUtil::addUnixMonths(trafTime, count);
    case TrafUnitType::TrafTotal:
        return trafTime; // the only one
    }

    return trafTime;
}

QString TrafUnitType::formatTrafUnit(qint64 bytes) const
{
    if (bytes == 0) {
        return "0";
    }

    const auto unit = this->unit();

    const int trafPrec = (unit == TrafUnitType::UnitBytes) ? 0 : 2;

    if (unit == TrafUnitType::UnitAdaptive) {
        return FormatUtil::formatDataSize(bytes, trafPrec);
    }

    return FormatUtil::formatSize(bytes, unitPower(), trafPrec);
}

QString TrafUnitType::formatTrafTime(qint32 trafTime) const
{
    const qint64 unixTime = DateUtil::toUnixTime(trafTime);

    switch (type()) {
    case TrafUnitType::TrafHourly:
        return DateUtil::formatHour(unixTime);
    case TrafUnitType::TrafDaily:
        return DateUtil::formatDay(unixTime);
    case TrafUnitType::TrafMonthly:
        return DateUtil::formatMonth(unixTime);
    case TrafUnitType::TrafTotal:
        return DateUtil::formatHour(unixTime);
    }

    return {};
}
