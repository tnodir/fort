#ifndef VIRUSTOTALLIMITER_H
#define VIRUSTOTALLIMITER_H

#include <QList>

#include "virustotalreport.h"

// The public API's limits: 4 requests per minute, 500 per UTC day. They are of an API key.
// The times are in msecs since the epoch; when the clock is set back, the later ones don't count:
// the server's reply restores the pause
class VirusTotalLimiter
{
public:
    // How long the next request must wait; 0, when it may be sent
    qint64 waitMsecs(qint64 now) const;

    void addRequest(qint64 now);

    // The server doesn't tell which limit is exceeded: each such reply in a row doubles the pause
    void addReply(VirusTotalReport::Status status, qint64 now);

private:
    qint64 minuteWaitMsecs(qint64 now) const;
    qint64 dayWaitMsecs(qint64 now) const;

private:
    int m_dayRequestCount = 0;

    qint64 m_day = 0;

    qint64 m_pauseTime = 0;
    qint64 m_pauseMsecs = 0;

    QList<qint64> m_requestTimes; // the last ones, by the minute's limit
};

#endif // VIRUSTOTALLIMITER_H
