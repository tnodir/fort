#include "virustotallimiter.h"

#include <algorithm>

namespace {

inline constexpr int MINUTE_MAX_REQUESTS = 4;
inline constexpr int DAY_MAX_REQUESTS = 500;

inline constexpr qint64 MINUTE_MSECS = 60 * 1000;
inline constexpr qint64 HOUR_MSECS = 60 * MINUTE_MSECS;
inline constexpr qint64 DAY_MSECS = 24 * HOUR_MSECS;

inline constexpr qint64 PAUSE_MIN_MSECS = MINUTE_MSECS;
inline constexpr qint64 PAUSE_MAX_MSECS = HOUR_MSECS;

qint64 remainingMsecs(qint64 startTime, qint64 periodMsecs, qint64 now)
{
    if (now < startTime)
        return 0;

    return qMax(startTime + periodMsecs - now, qint64(0));
}

}

qint64 VirusTotalLimiter::waitMsecs(qint64 now) const
{
    return std::max({ remainingMsecs(m_pauseTime, m_pauseMsecs, now), minuteWaitMsecs(now),
            dayWaitMsecs(now) });
}

qint64 VirusTotalLimiter::minuteWaitMsecs(qint64 now) const
{
    if (m_requestTimes.size() < MINUTE_MAX_REQUESTS)
        return 0;

    return remainingMsecs(m_requestTimes.first(), MINUTE_MSECS, now);
}

qint64 VirusTotalLimiter::dayWaitMsecs(qint64 now) const
{
    if (m_dayRequestCount < DAY_MAX_REQUESTS || now / DAY_MSECS != m_day)
        return 0;

    return remainingMsecs(m_day * DAY_MSECS, DAY_MSECS, now);
}

void VirusTotalLimiter::addRequest(qint64 now)
{
    if (m_requestTimes.size() >= MINUTE_MAX_REQUESTS) {
        m_requestTimes.removeFirst();
    }
    m_requestTimes.append(now);

    const qint64 day = now / DAY_MSECS;
    if (m_day != day) {
        m_day = day;
        m_dayRequestCount = 0;
    }
    ++m_dayRequestCount;
}

void VirusTotalLimiter::addReply(VirusTotalReport::Status status, qint64 now)
{
    switch (status) {
    case VirusTotalReport::StatusLimitExceeded:
        m_pauseTime = now;
        m_pauseMsecs = qBound(PAUSE_MIN_MSECS, m_pauseMsecs * 2, PAUSE_MAX_MSECS);
        break;
    case VirusTotalReport::StatusFound:
    case VirusTotalReport::StatusNotFound:
        m_pauseMsecs = 0;
        break;
    default:
        break; // the limit isn't known
    }
}
