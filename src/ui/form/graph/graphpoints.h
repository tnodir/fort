#ifndef GRAPHPOINTS_H
#define GRAPHPOINTS_H

#include <QList>

struct GraphPoint
{
    qint64 unixTime = 0;
    quint64 inBits = 0;
    quint64 outBits = 0;
};

// The seconds' points sorted by their time
class GraphPoints
{
public:
    using const_iterator = QList<GraphPoint>::const_iterator;

    const_iterator begin() const { return m_points.cbegin(); }
    const_iterator end() const { return m_points.cend(); }

    qint64 firstUnixTime() const;
    qint64 lastUnixTime() const;

    GraphPoint pointAt(qint64 unixTime) const;

    // Keeps the points of the last maxSeconds
    void add(const GraphPoint &point, int maxSeconds);

private:
    int pointIndex(qint64 unixTime) const;
    bool isPointAt(int index, qint64 unixTime) const;

    void removeOldPoints(qint64 unixTime, int maxSeconds);
    void mergePoint(const GraphPoint &point);

private:
    QList<GraphPoint> m_points;
};

#endif // GRAPHPOINTS_H
