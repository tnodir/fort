#ifndef ACTIVITYHISTORY_H
#define ACTIVITYHISTORY_H

#include <QHash>

#include <form/graph/graphpoints.h>

#include "activitysnapshot.h"

// The traffic of the last minutes by seconds: of all the flows, of the Programs, the processes and
// the flows. The seconds without traffic aren't kept.
class ActivityHistory
{
public:
    static constexpr int maxSeconds = 600;

    // The flows' bytes since the previous snapshot are of the time's second
    void add(const ActivitySnapshot &snapshot, qint64 unixTime);

    void clear();

    // Each second from the history's start to the time
    GraphPoints totalPoints(qint64 unixTime) const;
    GraphPoints appPoints(const ActivityAppKey &key, qint64 unixTime) const;
    GraphPoints procPoints(quint32 pid, qint64 unixTime) const;
    GraphPoints flowPoints(const ActivityFlowKey &key, qint64 unixTime) const;

private:
    void addFlowsPoints(const ActivitySnapshot &snapshot,
            const QHash<ActivityFlowKey, ActivityTraf> &flowTrafs, qint64 unixTime);
    void addFlowPoint(
            const ActivitySnapshot &snapshot, const ActivityFlowKey &key, const GraphPoint &point);

    void removeOldPoints(const ActivitySnapshot &snapshot, qint64 unixTime);

    GraphPoints secondsPoints(const GraphPoints &points, qint64 unixTime) const;

private:
    qint64 m_startTime = 0; // of the first snapshot, 0: without it

    QHash<ActivityFlowKey, ActivityTraf> m_flowTrafs; // of the previous snapshot

    GraphPoints m_total;
    QHash<ActivityAppKey, GraphPoints> m_apps;
    QHash<quint32, GraphPoints> m_procs;
    QHash<ActivityFlowKey, GraphPoints> m_flows;
};

#endif // ACTIVITYHISTORY_H
