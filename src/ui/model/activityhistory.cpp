#include "activityhistory.h"

namespace {

// The bytes are less than the previous ones, when the flow is added to the DB again
quint64 addedBits(qint64 bytes, qint64 prevBytes)
{
    return quint64((bytes < prevBytes) ? bytes : bytes - prevBytes) * 8;
}

GraphPoint addedPoint(const ActivityTraf &traf, const ActivityTraf &prevTraf, qint64 unixTime)
{
    return {
        .unixTime = unixTime,
        .inBits = addedBits(traf.inBytes, prevTraf.inBytes),
        .outBits = addedBits(traf.outBytes, prevTraf.outBytes),
    };
}

QHash<ActivityFlowKey, ActivityTraf> flowTrafsOf(const ActivitySnapshot &snapshot)
{
    QHash<ActivityFlowKey, ActivityTraf> flowTrafs;

    for (const auto &flow : snapshot.flows) {
        if (!flow.listen) {
            flowTrafs.insert(flow.key(), flow.traf);
        }
    }

    return flowTrafs;
}

}

void ActivityHistory::add(const ActivitySnapshot &snapshot, qint64 unixTime)
{
    // The clock is moved back before the start
    if (unixTime < m_startTime) {
        clear();
    }

    const auto flowTrafs = flowTrafsOf(snapshot);

    // The first snapshot's bytes are of the time before the history
    if (m_startTime == 0) {
        m_startTime = unixTime;
    } else {
        addFlowsPoints(snapshot, flowTrafs, unixTime);
    }

    m_flowTrafs = flowTrafs;

    removeOldPoints(snapshot, unixTime);
}

void ActivityHistory::clear()
{
    *this = {};
}

GraphPoints ActivityHistory::totalPoints(qint64 unixTime) const
{
    return secondsPoints(m_total, unixTime);
}

GraphPoints ActivityHistory::appPoints(const ActivityAppKey &key, qint64 unixTime) const
{
    return secondsPoints(m_apps.value(key), unixTime);
}

GraphPoints ActivityHistory::procPoints(quint32 pid, qint64 unixTime) const
{
    return secondsPoints(m_procs.value(pid), unixTime);
}

GraphPoints ActivityHistory::flowPoints(const ActivityFlowKey &key, qint64 unixTime) const
{
    return secondsPoints(m_flows.value(key), unixTime);
}

void ActivityHistory::addFlowsPoints(const ActivitySnapshot &snapshot,
        const QHash<ActivityFlowKey, ActivityTraf> &flowTrafs, qint64 unixTime)
{
    for (auto it = flowTrafs.cbegin(); it != flowTrafs.cend(); ++it) {
        // A new flow's bytes are all since the previous snapshot
        const GraphPoint point = addedPoint(it.value(), m_flowTrafs.value(it.key()), unixTime);

        if (point.inBits != 0 || point.outBits != 0) {
            addFlowPoint(snapshot, it.key(), point);
        }
    }
}

void ActivityHistory::addFlowPoint(
        const ActivitySnapshot &snapshot, const ActivityFlowKey &key, const GraphPoint &point)
{
    const ActivityAppKey appKey = snapshot.procs.value(key.pid).appKey();

    m_total.add(point, maxSeconds);
    m_apps[appKey].add(point, maxSeconds);
    m_procs[key.pid].add(point, maxSeconds);
    m_flows[key].add(point, maxSeconds);
}

void ActivityHistory::removeOldPoints(const ActivitySnapshot &snapshot, qint64 unixTime)
{
    const auto isOld = [&](const GraphPoints &points) {
        return points.lastUnixTime() < unixTime - maxSeconds;
    };

    // A Program may be shown again by its new process
    m_apps.removeIf([&](const auto &it) { return isOld(*it); });

    // The PIDs and the flows' ids may be reused
    m_procs.removeIf(
            [&](const auto &it) { return !snapshot.procs.contains(it.key()) || isOld(*it); });
    m_flows.removeIf([&](const auto &it) { return !m_flowTrafs.contains(it.key()) || isOld(*it); });
}

GraphPoints ActivityHistory::secondsPoints(const GraphPoints &points, qint64 unixTime) const
{
    GraphPoints res;

    if (m_startTime == 0)
        return res;

    for (qint64 t = qMax(m_startTime, unixTime - maxSeconds); t <= unixTime; ++t) {
        GraphPoint point = points.pointAt(t);
        point.unixTime = t;

        res.add(point, maxSeconds);
    }

    return res;
}
