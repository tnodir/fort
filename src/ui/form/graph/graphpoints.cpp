#include "graphpoints.h"

#include <algorithm>

qint64 GraphPoints::firstUnixTime() const
{
    return m_points.isEmpty() ? 0 : m_points.constFirst().unixTime;
}

qint64 GraphPoints::lastUnixTime() const
{
    return m_points.isEmpty() ? 0 : m_points.constLast().unixTime;
}

GraphPoint GraphPoints::pointAt(qint64 unixTime) const
{
    const int index = pointIndex(unixTime);

    return isPointAt(index, unixTime) ? m_points.at(index) : GraphPoint();
}

void GraphPoints::add(const GraphPoint &point, int maxSeconds)
{
    const qint64 lastTime = lastUnixTime();

    if (point.unixTime > lastTime) {
        removeOldPoints(point.unixTime, maxSeconds);
        m_points.append(point);
    } else if (point.unixTime < lastTime - maxSeconds) {
        // The clock is moved back too far
        m_points = { point };
    } else {
        // The current or a delayed past second
        mergePoint(point);
    }
}

int GraphPoints::pointIndex(qint64 unixTime) const
{
    const auto it = std::lower_bound(m_points.cbegin(), m_points.cend(), unixTime,
            [](const GraphPoint &point, qint64 t) { return point.unixTime < t; });

    return int(it - m_points.cbegin());
}

bool GraphPoints::isPointAt(int index, qint64 unixTime) const
{
    return index < m_points.size() && m_points.at(index).unixTime == unixTime;
}

void GraphPoints::removeOldPoints(qint64 unixTime, int maxSeconds)
{
    const qint64 rangeLower = unixTime - maxSeconds;

    m_points.remove(0, pointIndex(rangeLower));
}

void GraphPoints::mergePoint(const GraphPoint &point)
{
    const int index = pointIndex(point.unixTime);

    if (!isPointAt(index, point.unixTime)) {
        m_points.insert(index, point);
        return;
    }

    GraphPoint &oldPoint = m_points[index];
    oldPoint.inBits += point.inBits;
    oldPoint.outBits += point.outBits;
}
