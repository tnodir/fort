#include "connhistoryfilter.h"

#include <util/dateutil.h>

qint64 ConnHistoryFilter::startTime() const
{
    const QDateTime now = DateUtil::now();

    switch (period) {
    case HistoryPeriod::Today:
        return now.date().startOfDay().toSecsSinceEpoch();
    case HistoryPeriod::Last24Hours:
        return now.addSecs(-24 * 3600).toSecsSinceEpoch();
    case HistoryPeriod::Last7Days:
        return now.addDays(-7).toSecsSinceEpoch();
    case HistoryPeriod::Last30Days:
        return now.addDays(-30).toSecsSinceEpoch();
    case HistoryPeriod::LastYear:
        return now.addYears(-1).toSecsSinceEpoch();
    default:
        return 0;
    }
}
