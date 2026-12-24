#ifndef CONNHISTORYFILTER_H
#define CONNHISTORYFILTER_H

#include <QString>
#include <qnamespace.h>

#include <util/conf/connapp.h>

enum class HistoryPeriod : qint8 {
    Today = 0,
    Last24Hours,
    Last7Days,
    Last30Days,
    LastYear,
    All,
    Count,
};

// The filter of the connections' history: of its connections and of its traffic
struct ConnHistoryFilter
{
    bool operator==(const ConnHistoryFilter &o) const = default;

    // Of the period, 0: all
    qint64 startTime() const;

    bool onlyOpened = false; // of the connections only
    HistoryPeriod period = HistoryPeriod::Today;
    Qt::CheckState inboundState = Qt::PartiallyChecked; // any direction

    QString text; // the words to contain or the regular expression after '/'
    QString hostName; // the recorded name, else the address
    ConnApp app;
};

#endif // CONNHISTORYFILTER_H
