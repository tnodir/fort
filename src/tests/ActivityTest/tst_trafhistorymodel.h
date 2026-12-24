#pragma once

#include <localtimezone.h>
#include <model/trafhistorymodel.h>
#include <stat/conntrafids.h>

#include "tst_connhistorymodel.h"

class TrafHistoryModelTest : public HistoryModelTest
{
    // Test interface
protected:
    void SetUp() override;

    void setFilter(const ConnHistoryFilter &filter);

    // The rows' texts of the column, comma separated
    QString texts(TrafHistoryColumn column) const;

    QString cellText(int row, TrafHistoryColumn column, int role = Qt::DisplayRole) const;

    // The traffic of the first program and host
    void addHourTraf(qint32 unixHour, int inBytes);

    // Of the row's periods
    qint64 periodsInBytes(int row) const;

    // The contiguous periods from the current one down to the start hour's one
    void checkPeriods(const QMap<qint32, int> &hourBytes, qint32 startHour) const;

protected:
    TrafHistoryModel m_model;
};

void TrafHistoryModelTest::SetUp()
{
    HistoryModelTest::SetUp();

    m_model.initialize();
    m_model.setUnit(TrafUnitType::UnitBytes);
    m_model.setActive(true);
}

void TrafHistoryModelTest::setFilter(const ConnHistoryFilter &filter)
{
    m_model.setFilter(filter);
    m_model.reset(); // not by the timer
}

QString TrafHistoryModelTest::texts(TrafHistoryColumn column) const
{
    QStringList list;
    for (int row = 0; row < m_model.rowCount(); ++row) {
        list << cellText(row, column);
    }
    return list.join(',');
}

QString TrafHistoryModelTest::cellText(int row, TrafHistoryColumn column, int role) const
{
    return m_model.data(m_model.index(row, int(column)), role).toString();
}

void TrafHistoryModelTest::addHourTraf(qint32 unixHour, int inBytes)
{
    ASSERT_TRUE(m_manager->sqliteDb()->executeStr(
            QString("INSERT INTO traffic_host_hour VALUES(%1, 1, 1, 443, 6, 0, %2, 0);")
                    .arg(unixHour)
                    .arg(inBytes)));
}

qint64 TrafHistoryModelTest::periodsInBytes(int row) const
{
    qint64 inBytes = 0;
    for (const auto &period : m_model.trafficPeriods(row)) {
        inBytes += period.bytes.inBytes;
    }
    return inBytes;
}

void TrafHistoryModelTest::checkPeriods(const QMap<qint32, int> &hourBytes, qint32 startHour) const
{
    TrafUnitType unitType;
    unitType.setType(m_model.trafType());

    const auto periodTime = [&](qint32 unixHour) {
        return unitType.trafTimeAt(DateUtil::toUnixTime(unixHour));
    };

    QMap<qint32, int> periodBytes;
    for (auto it = hourBytes.lowerBound(startHour); it != hourBytes.cend(); ++it) {
        periodBytes[periodTime(it.key())] += it.value();
    }

    qint32 trafTime = unitType.trafTimeAt(m_startTime);

    const auto periods = m_model.trafficPeriods(-1);
    for (const auto &period : periods) {
        ASSERT_EQ(period.trafTime, trafTime);
        ASSERT_EQ(period.bytes.inBytes, periodBytes.take(trafTime)) << trafTime;

        trafTime = unitType.addPeriods(trafTime, -1);
    }

    ASSERT_EQ(periods.last().trafTime, periodTime(startHour));
    ASSERT_TRUE(periodBytes.isEmpty());
}

TEST_F(TrafHistoryModelTest, addressText)
{
    LogEntryConn conn = makeHostConn(1, QString());
    conn.setIsIPv6(true);
    conn.setRemoteIp6ByView(NetUtil::ip6ToArrayView(NetFormatUtil::textToIp6("2001:db8::5")));
    logShortConn(conn);
    m_manager->flush();

    m_model.setGroup(TrafHistoryGroup::Hosts);
    m_model.reset();
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), "[2001:db8::5]");

    // The filter is by the DB's text
    ASSERT_EQ(m_model.trafRowAt(0).remoteHost, "2001:db8::5");
    setFilter({ .hostName = "2001:db8::5" });
    ASSERT_EQ(m_model.rowCount(), 1);
}

TEST_F(TrafHistoryModelTest, groups)
{
    logShortConn(makeHostConn(1, "a.com"), 5);
    logShortConn(makeHostConn(2, "b.com"), 4);
    logShortConn(makeHostConn(3, "b.com", testParentPath), 7);

    LogEntryConn inboundConn = makeHostConn(4, "a.com");
    inboundConn.setInbound(true);
    logShortConn(inboundConn, 1);
    m_manager->flush();
    setFilter({ .period = HistoryPeriod::All });

    // By the sum
    ASSERT_EQ(texts(TrafHistoryColumn::Program), "Zeta,Alpha");
    ASSERT_TRUE(cellText(0, TrafHistoryColumn::Sum).startsWith("10"));
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), ",");
    ASSERT_EQ(m_model.totalCount(), 2);
    ASSERT_EQ(m_model.totalBytes().inBytes, 17);
    ASSERT_EQ(m_model.trafRowAt(1).appPath, testParentPath);
    ASSERT_FALSE(m_model.isOtherHost(m_model.trafRowAt(0)));

    m_model.setGroup(TrafHistoryGroup::Hosts);
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), "b.com,a.com");
    ASSERT_TRUE(cellText(0, TrafHistoryColumn::Download).startsWith("11"));
    ASSERT_EQ(texts(TrafHistoryColumn::Program), ",");

    m_model.setGroup(TrafHistoryGroup::Details);
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), "b.com,a.com,b.com,a.com");
    ASSERT_EQ(texts(TrafHistoryColumn::Program), "Alpha,Zeta,Zeta,Zeta");
    ASSERT_EQ(texts(TrafHistoryColumn::Port), "443,443,443,1000");
    ASSERT_EQ(texts(TrafHistoryColumn::Protocol), "TCP,TCP,TCP,TCP");
    ASSERT_EQ(m_model.totalBytes().inBytes, 17);

    // Each column has its order
    for (int column = 0; column < int(TrafHistoryColumn::Count); ++column) {
        m_model.sort(column, Qt::AscendingOrder);
        ASSERT_EQ(m_model.rowCount(), 4) << column;
    }

    // Not by a hidden column
    m_model.sort(int(TrafHistoryColumn::Port), Qt::AscendingOrder);
    m_model.setGroup(TrafHistoryGroup::Hosts);
    ASSERT_EQ(m_model.sortedColumn(), TrafHistoryColumn::Sum);
    ASSERT_EQ(m_model.sortOrder(), Qt::DescendingOrder);
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), "b.com,a.com");
    m_model.setGroup(TrafHistoryGroup::Details);

    m_model.sort(int(TrafHistoryColumn::Program), Qt::AscendingOrder);
    ASSERT_EQ(texts(TrafHistoryColumn::Program), "Alpha,Zeta,Zeta,Zeta");
    ASSERT_EQ(texts(TrafHistoryColumn::HostName), "b.com,a.com,b.com,a.com");
}

TEST_F(TrafHistoryModelTest, filters)
{
    constexpr qint64 hourSecs = 3600;

    LogEntryConn oldConn = makeHostConn(1, "old.com");
    oldConn.setConnTime(m_startTime - 50 * hourSecs);
    logShortConn(oldConn, 100);

    // The traffic is in its hours, not in the hour of the connection's start
    LogEntryConn longConn = makeHostConn(2, "long.com", testParentPath);
    longConn.setConnTime(m_startTime - 49 * hourSecs);
    m_manager->logConn(longConn);
    logTraf(2, 20, 0, m_startTime - 49 * hourSecs);
    logTraf(2, 3, 0, m_startTime);

    logShortConn(makeHostConn(3, {}), 1);
    m_manager->tearDown(); // written without the old ones' removal

    const auto filterHosts = [&](const ConnHistoryFilter &filter) {
        setFilter(filter);
        return texts(TrafHistoryColumn::HostName);
    };

    m_model.setGroup(TrafHistoryGroup::Hosts);
    ASSERT_EQ(filterHosts({ .period = HistoryPeriod::Last24Hours }), "long.com,8.8.8.8");
    ASSERT_EQ(m_model.totalBytes().inBytes, 4);

    ASSERT_EQ(filterHosts({ .period = HistoryPeriod::All }), "old.com,long.com,8.8.8.8");
    ASSERT_EQ(m_model.totalBytes().inBytes, 124);

    constexpr auto all = HistoryPeriod::All;
    ASSERT_EQ(filterHosts({ .period = all, .app = { .appPath = testParentPath } }), "long.com");
    ASSERT_EQ(filterHosts({ .period = all, .hostName = "8.8.8.8" }), "8.8.8.8");
    ASSERT_EQ(filterHosts({ .period = all, .inboundState = Qt::Checked }), "");
    ASSERT_EQ(filterHosts({ .period = all, .text = "alpha" }), "long.com");
    ASSERT_EQ(filterHosts({ .period = all, .text = "zeta old" }), "old.com");
    ASSERT_EQ(filterHosts({ .period = all, .text = "8.8.8.8" }), "8.8.8.8");
    ASSERT_EQ(filterHosts({ .period = all, .text = "/^(old|long)" }), "old.com,long.com");
}

TEST_F(TrafHistoryModelTest, otherHosts)
{
    constexpr int maxCount = ConnTrafIds::MaxAppHostCount;

    for (int i = 1; i <= maxCount + 2; ++i) {
        LogEntryConn conn = makeHostConn(i, QString::number(i));
        conn.setConnTime(m_startTime);
        logShortConn(conn, 1000);
    }
    m_manager->flush();
    setFilter({ .period = HistoryPeriod::All });

    m_model.setGroup(TrafHistoryGroup::Hosts);
    ASSERT_EQ(m_model.totalCount(), maxCount + 1);
    ASSERT_TRUE(m_model.isOtherHost(m_model.trafRowAt(0)));
    ASSERT_FALSE(m_model.isOtherHost(m_model.trafRowAt(1)));
    ASSERT_EQ(m_model.trafRowAt(0).bytes.inBytes, 2000);
    ASSERT_EQ(cellText(0, TrafHistoryColumn::HostName), "Other");
    ASSERT_TRUE(cellText(0, TrafHistoryColumn::HostName, Qt::ToolTipRole).contains("500"));

    m_model.setGroup(TrafHistoryGroup::Details);
    ASSERT_TRUE(m_model.isOtherHost(m_model.trafRowAt(0)));
    ASSERT_EQ(cellText(0, TrafHistoryColumn::Port), "");
}

TEST_F(TrafHistoryModelTest, rowsLimited)
{
    constexpr int maxCount = TrafHistoryModel::maxRowCount;

    // By the ports
    const auto addPorts = [&](int from, int to) {
        return m_manager->sqliteDb()->executeStr(
                QString("WITH RECURSIVE p(port) AS (SELECT %1 UNION ALL"
                        "    SELECT port + 1 FROM p WHERE port < %2)"
                        "  INSERT INTO traffic_host_hour SELECT %3, 1, 1, port, 6, 0, 2, 1 FROM p;")
                        .arg(from)
                        .arg(to)
                        .arg(DateUtil::getUnixHour(m_startTime)));
    };

    m_model.setGroup(TrafHistoryGroup::Details);

    ASSERT_TRUE(addPorts(1, maxCount - 1));
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), maxCount - 1);
    ASSERT_EQ(m_model.totalCount(), maxCount - 1);
    ASSERT_EQ(m_model.totalBytes().inBytes, 2 * (maxCount - 1));
    ASSERT_EQ(m_model.totalBytes().outBytes, maxCount - 1);

    // The groups aren't counted
    ASSERT_TRUE(addPorts(maxCount, maxCount + 10));
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), maxCount);
    ASSERT_EQ(m_model.totalCount(), -1);
    ASSERT_EQ(m_model.totalBytes().inBytes, 2 * (maxCount + 10));
    ASSERT_EQ(m_model.totalBytes().outBytes, maxCount + 10);
}

TEST_F(TrafHistoryModelTest, reloading)
{
    logShortConn(makeHostConn(1, "a.com"), 5);
    m_manager->flush();
    emit m_manager->historyChanged();
    ASSERT_EQ(m_model.totalBytes().inBytes, 5);

    // A long period isn't read anew by each write
    setFilter({ .period = HistoryPeriod::LastYear });
    logShortConn(makeHostConn(2, "a.com"), 1);
    m_manager->flush();
    emit m_manager->historyChanged();
    ASSERT_EQ(m_model.totalBytes().inBytes, 5);

    m_model.reset();
    ASSERT_EQ(m_model.totalBytes().inBytes, 6);

    // The program's row is kept by its path, not by its id
    const auto ids = m_model.idsByRows({ 0 });
    ASSERT_TRUE(m_manager->clearHistory());
    logShortConn(makeHostConn(3, "b.com", testParentPath));
    m_manager->flush();
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), 1);
    ASSERT_TRUE(m_model.rowsByIds(ids).isEmpty());
}

TEST_F(TrafHistoryModelTest, periodSteps)
{
    const qint32 nowHour = DateUtil::getUnixHour(m_startTime);
    constexpr int dayHours = 24;

    // With gaps
    QMap<qint32, int> hourBytes;
    for (const int hours : { 0, 1, 5, 23, 30, 6 * dayHours, 20 * dayHours, 21 * dayHours,
                 100 * dayHours, 300 * dayHours, 800 * dayHours }) {
        hourBytes.insert(nowHour - hours, 1 << hourBytes.size());
        addHourTraf(nowHour - hours, hourBytes.value(nowHour - hours));
    }

    // The clock was set back
    addHourTraf(nowHour + 40 * dayHours, 1 << 20);

    struct PeriodStep
    {
        HistoryPeriod period;
        TrafUnitType::TrafType trafType;
    };

    static constexpr PeriodStep steps[] = {
        { HistoryPeriod::Today, TrafUnitType::TrafHourly },
        { HistoryPeriod::Last24Hours, TrafUnitType::TrafHourly },
        { HistoryPeriod::Last7Days, TrafUnitType::TrafHourly },
        { HistoryPeriod::Last30Days, TrafUnitType::TrafDaily },
        { HistoryPeriod::LastYear, TrafUnitType::TrafMonthly },
        { HistoryPeriod::All, TrafUnitType::TrafMonthly },
    };
    static_assert(std::size(steps) == int(HistoryPeriod::Count));

    for (const char *tz : { "UTC0", "EST5EDT", "CET-1CEST" }) {
        const LocalTimeZone timeZone(tz);

        for (const auto &[period, trafType] : steps) {
            SCOPED_TRACE(std::string(tz) + ' ' + std::to_string(int(period)));

            const ConnHistoryFilter filter = { .period = period };
            setFilter(filter);
            m_model.reset(); // the same filter by another time zone
            ASSERT_EQ(m_model.trafType(), trafType);

            const qint32 startHour = (period == HistoryPeriod::All)
                    ? hourBytes.firstKey()
                    : DateUtil::getUnixHour(filter.startTime());

            checkPeriods(hourBytes, startHour);
        }
    }
}

TEST_F(TrafHistoryModelTest, emptyPeriods)
{
    setFilter({ .period = HistoryPeriod::All });
    ASSERT_EQ(m_model.trafficPeriods(-1).size(), 1);

    setFilter({ .period = HistoryPeriod::LastYear });
    ASSERT_EQ(m_model.trafficPeriods(-1).size(), 13);
    ASSERT_EQ(periodsInBytes(-1), 0);
}

TEST_F(TrafHistoryModelTest, rowPeriods)
{
    constexpr int maxCount = ConnTrafIds::MaxAppHostCount;

    logShortConn(makeHostConn(1, "a.com"), 10000);
    logShortConn(makeHostConn(2, "a.com", testParentPath), 20000);

    LogEntryConn inboundConn = makeHostConn(3, "a.com");
    inboundConn.setInbound(true);
    logShortConn(inboundConn, 40000);

    for (int i = 1; i <= maxCount + 1; ++i) {
        LogEntryConn conn = makeHostConn(3 + i, QString::number(i));
        conn.setConnTime(m_startTime);
        logShortConn(conn, 1);
    }
    m_manager->flush();
    setFilter({ .period = HistoryPeriod::Last24Hours });

    for (const auto group :
            { TrafHistoryGroup::Programs, TrafHistoryGroup::Hosts, TrafHistoryGroup::Details }) {
        m_model.setGroup(group);

        bool hasOther = false;
        for (int row = 0; row < m_model.rowCount(); ++row) {
            const TrafHistoryRow trafRow = m_model.trafRowAt(row);
            hasOther |= m_model.isOtherHost(trafRow);

            ASSERT_EQ(periodsInBytes(row), trafRow.bytes.inBytes) << int(group) << ' ' << row;
        }
        ASSERT_EQ(hasOther, group != TrafHistoryGroup::Programs);
        ASSERT_EQ(periodsInBytes(-1), m_model.totalBytes().inBytes);
    }

    ASSERT_EQ(m_model.rowText(0), "Zeta, a.com, 1000, TCP, In");
    ASSERT_EQ(m_model.rowText(-1), "");

    // Of the filter's traffic only
    m_model.setGroup(TrafHistoryGroup::Hosts);
    setFilter({ .period = HistoryPeriod::All, .app = { .appPath = testParentPath } });
    ASSERT_EQ(m_model.rowText(0), "a.com");
    ASSERT_EQ(periodsInBytes(0), 20000);
    ASSERT_EQ(periodsInBytes(-1), 20000);
}

TEST_F(TrafHistoryModelTest, rowPeriodsAfterClearing)
{
    logShortConn(makeHostConn(1, "a.com"), 5);
    m_manager->flush();
    setFilter({ .period = HistoryPeriod::All });
    ASSERT_EQ(periodsInBytes(0), 5);

    // The old row's ids are of another program now
    ASSERT_TRUE(m_manager->clearHistory());
    logShortConn(makeHostConn(2, "b.com", testParentPath), 7);
    m_manager->flush();
    ASSERT_EQ(m_model.trafRowAt(0).appId, dbValue("SELECT app_id FROM app;"));
    ASSERT_EQ(periodsInBytes(0), 0);
}
