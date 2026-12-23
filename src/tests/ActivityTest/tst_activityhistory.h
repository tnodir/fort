#pragma once

#include <googletest.h>

#include <model/activityhistory.h>

class ActivityHistoryTest : public Test
{
    // Test interface
protected:
    void addProc(quint32 pid, qint64 appId, const QString &path = {});
    void setFlow(quint32 pid, quint64 id, qint64 inBytes, qint64 outBytes = 0);
    void removeFlow(quint32 pid, quint64 id);

    static QList<quint64> inBytes(const GraphPoints &points);

protected:
    ActivitySnapshot m_snapshot;
    ActivityHistory m_history;
};

void ActivityHistoryTest::addProc(quint32 pid, qint64 appId, const QString &path)
{
    ActivityProcRow row;
    row.pid = pid;
    row.appId = appId;
    row.path = path;

    m_snapshot.procs.insert(pid, row);
}

void ActivityHistoryTest::setFlow(quint32 pid, quint64 id, qint64 inBytes, qint64 outBytes)
{
    ActivityFlowRow row;
    row.pid = pid;
    row.id = id;
    row.traf.inBytes = inBytes;
    row.traf.outBytes = outBytes;

    m_snapshot.flows.insert(row.key(), row);
}

void ActivityHistoryTest::removeFlow(quint32 pid, quint64 id)
{
    m_snapshot.flows.remove({ .pid = pid, .id = id });
}

QList<quint64> ActivityHistoryTest::inBytes(const GraphPoints &points)
{
    QList<quint64> list;

    for (const GraphPoint &point : points) {
        list.append(point.inBits / 8);
    }

    return list;
}

TEST_F(ActivityHistoryTest, sumsFlowsBySeconds)
{
    addProc(10, /*appId=*/1);
    addProc(11, /*appId=*/1);
    addProc(12, /*appId=*/0, "C:\\test\\c.exe");

    // The bytes before the history aren't counted
    setFlow(10, 1, 1000, 500);
    m_history.add(m_snapshot, 100);

    setFlow(10, 1, 1010, 503);
    m_history.add(m_snapshot, 101);

    // The same second's snapshot with new flows
    setFlow(10, 1, 1030, 503);
    setFlow(11, 2, 5);
    setFlow(12, 3, 7);
    m_history.add(m_snapshot, 101);

    // Without traffic in the second 102
    setFlow(10, 1, 1031, 503);
    m_history.add(m_snapshot, 103);

    using List = QList<quint64>;

    ASSERT_EQ(inBytes(m_history.totalPoints(104)), List({ 0, 42, 0, 1, 0 }));
    ASSERT_EQ(inBytes(m_history.appPoints({ .appId = 1 }, 104)), List({ 0, 35, 0, 1, 0 }));
    ASSERT_EQ(inBytes(m_history.appPoints({ .path = "C:\\test\\c.exe" }, 104)),
            List({ 0, 7, 0, 0, 0 }));
    ASSERT_EQ(inBytes(m_history.procPoints(10, 104)), List({ 0, 30, 0, 1, 0 }));
    ASSERT_EQ(inBytes(m_history.procPoints(11, 104)), List({ 0, 5, 0, 0, 0 }));
    ASSERT_EQ(inBytes(m_history.flowPoints({ .pid = 10, .id = 1 }, 104)), List({ 0, 30, 0, 1, 0 }));

    const GraphPoint point = m_history.totalPoints(104).pointAt(101);
    ASSERT_EQ(point.unixTime, 101);
    ASSERT_EQ(point.outBits, 3 * 8);
}

TEST_F(ActivityHistoryTest, clearedHistoryRestarted)
{
    addProc(10, /*appId=*/1);
    setFlow(10, 1, 0);
    m_history.add(m_snapshot, 100);

    setFlow(10, 1, 3);
    m_history.add(m_snapshot, 101);

    m_history.clear();
    ASSERT_TRUE(inBytes(m_history.totalPoints(102)).isEmpty());

    setFlow(10, 1, 1000);
    m_history.add(m_snapshot, 103);

    setFlow(10, 1, 1004);
    m_history.add(m_snapshot, 104);

    // The bytes before the new start aren't counted
    ASSERT_EQ(inBytes(m_history.totalPoints(104)), QList<quint64>({ 0, 4 }));
}

TEST_F(ActivityHistoryTest, vanishedFlowsRemoved)
{
    const ActivityFlowKey key = { .pid = 10, .id = 1 };

    addProc(10, /*appId=*/1);
    m_history.add(m_snapshot, 100);

    setFlow(10, 1, 8);
    m_history.add(m_snapshot, 101);

    removeFlow(10, 1);
    m_snapshot.procs.clear();
    m_history.add(m_snapshot, 102);

    // The Program's traffic stays
    ASSERT_EQ(inBytes(m_history.appPoints({ .appId = 1 }, 102)), QList<quint64>({ 0, 8, 0 }));
    ASSERT_EQ(inBytes(m_history.procPoints(10, 102)), QList<quint64>({ 0, 0, 0 }));
    ASSERT_EQ(inBytes(m_history.flowPoints(key, 102)), QList<quint64>({ 0, 0, 0 }));

    // The flow added to the DB again has less bytes
    addProc(10, /*appId=*/1);
    setFlow(10, 1, 8);
    m_history.add(m_snapshot, 103);
    setFlow(10, 1, 2);
    m_history.add(m_snapshot, 104);

    ASSERT_EQ(inBytes(m_history.flowPoints(key, 104)), QList<quint64>({ 0, 0, 0, 8, 2 }));
}

TEST_F(ActivityHistoryTest, secondsLimited)
{
    constexpr int maxSeconds = ActivityHistory::maxSeconds;

    addProc(10, /*appId=*/1);
    m_history.add(m_snapshot, 100);

    setFlow(10, 1, 8);
    m_history.add(m_snapshot, 101);
    m_history.add(m_snapshot, 102 + maxSeconds);

    const auto bytes = inBytes(m_history.totalPoints(102 + maxSeconds));
    ASSERT_EQ(bytes.size(), maxSeconds + 1);
    ASSERT_EQ(bytes.count(0), bytes.size());

    // The clock is moved back
    m_history.add(m_snapshot, 50);
    ASSERT_EQ(inBytes(m_history.totalPoints(51)), QList<quint64>({ 0, 0 }));
}
