#pragma once

#include <googletest.h>

#include <model/connhistorymodel.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

#include <mocks/countingappinfocache.h>

#include "tst_conntraf.h"

// The history's models by its manager's written rows
class HistoryModelTest : public ConnTrafTest
{
    // Test interface
protected:
    void SetUp() override;

    LogEntryConn makeHostConn(
            quint64 flowId, const QString &host, const QString &path = testPath) const;

protected:
    NiceMock<CountingAppInfoCache> m_appInfoCache;
};

class ConnHistoryModelTest : public HistoryModelTest
{
    // Test interface
protected:
    void SetUp() override;

    void setFilter(const ConnHistoryFilter &filter);

    // The hosts of the rows, comma separated
    QString hosts() const;

    QString cellText(int row, ConnHistoryColumn column, int role = Qt::DisplayRole) const;

protected:
    ConnHistoryModel m_model;
};

void HistoryModelTest::SetUp()
{
    ConnTrafTest::SetUp();

    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<ConnTrafManager>(*m_manager);

    m_appInfoCache.names = { { testPath, "Zeta" }, { testParentPath, "Alpha" } };
}

LogEntryConn HistoryModelTest::makeHostConn(
        quint64 flowId, const QString &host, const QString &path) const
{
    LogEntryConn conn = makeFlowConn(flowId);
    conn.setKernelPath(path);
    conn.setRemoteHost(host);
    conn.setConnTime(m_startTime + flowId);
    return conn;
}

void ConnHistoryModelTest::SetUp()
{
    HistoryModelTest::SetUp();

    m_model.initialize();
    m_model.setActive(true);
}

void ConnHistoryModelTest::setFilter(const ConnHistoryFilter &filter)
{
    m_model.setFilter(filter);
    m_model.reset(); // not by the timer
}

QString ConnHistoryModelTest::hosts() const
{
    QStringList list;
    for (int row = 0; row < m_model.rowCount(); ++row) {
        list << cellText(row, ConnHistoryColumn::RemoteHostName);
    }
    return list.join(',');
}

QString ConnHistoryModelTest::cellText(int row, ConnHistoryColumn column, int role) const
{
    return m_model.data(m_model.index(row, int(column)), role).toString();
}

TEST_F(ConnHistoryModelTest, rows)
{
    LogEntryConn conn = makeHostConn(1, "a.com");
    conn.setConnTime(m_startTime - 90061);
    m_manager->logConn(conn);
    logTraf(1, 2048, 1024, m_startTime);

    m_manager->logConn(makeHostConn(2, {}));
    logClosed(2, 1, 0, m_startTime + 2);
    flushAged();

    setFilter({ .period = HistoryPeriod::All });

    // The newest at first
    ASSERT_EQ(hosts(), "8.8.8.8,a.com");
    ASSERT_EQ(m_model.totalCount(), 2);
    ASSERT_EQ(m_model.totalBytes().inBytes, 2049);
    ASSERT_EQ(m_model.totalBytes().outBytes, 1024);

    ASSERT_FALSE(m_model.connRowAt(0).opened);
    ASSERT_EQ(cellText(0, ConnHistoryColumn::Duration), "0s");
    ASSERT_EQ(cellText(0, ConnHistoryColumn::Program), "Zeta");

    ASSERT_TRUE(m_model.connRowAt(1).opened);
    ASSERT_EQ(cellText(1, ConnHistoryColumn::Duration), "1d 1h 1m 1s");
    ASSERT_EQ(cellText(1, ConnHistoryColumn::Sum), "3.00 KB");
    ASSERT_EQ(cellText(1, ConnHistoryColumn::RemoteIp), "8.8.8.8");
    ASSERT_EQ(cellText(1, ConnHistoryColumn::RemoteHostName, Qt::ToolTipRole), "8.8.8.8\na.com");
    ASSERT_EQ(cellText(1, ConnHistoryColumn::ProcessId), QString::number(testPid));

    ASSERT_TRUE(m_model.connRowAt(2).isNull());
}

TEST_F(ConnHistoryModelTest, period)
{
    constexpr qint64 daySecs = 24 * 3600;

    const auto logOldConn = [&](quint64 flowId, int days, int endDays) {
        LogEntryConn conn = makeHostConn(flowId, QString::number(days));
        conn.setConnTime(m_startTime - days * daySecs);
        m_manager->logConn(conn);
        logClosed(flowId, 1, 0, m_startTime - endDays * daySecs);
    };

    logOldConn(1, 0, 0);
    logOldConn(2, 5, 4);
    logOldConn(3, 20, 3); // overlaps the 7 days
    logOldConn(4, 25, 25);
    logOldConn(5, 300, 300);
    logOldConn(6, 400, 400);
    m_manager->tearDown(); // written without the old ones' removal

    const auto periodHosts = [&](HistoryPeriod period) {
        setFilter({ .period = period });
        return hosts();
    };

    ASSERT_EQ(periodHosts(HistoryPeriod::Today), "0");
    ASSERT_EQ(periodHosts(HistoryPeriod::Last24Hours), "0");
    ASSERT_EQ(periodHosts(HistoryPeriod::Last7Days), "0,5,20");
    ASSERT_EQ(periodHosts(HistoryPeriod::Last30Days), "0,5,20,25");
    ASSERT_EQ(periodHosts(HistoryPeriod::LastYear), "0,5,20,25,300");
    ASSERT_EQ(periodHosts(HistoryPeriod::All), "0,5,20,25,300,400");
}

TEST_F(ConnHistoryModelTest, openedConnsOfPeriod)
{
    constexpr qint64 daySecs = 24 * 3600;

    // Without traffic in the period
    for (const quint64 flowId : { 1, 2 }) {
        LogEntryConn conn = makeHostConn(flowId, QString::number(flowId));
        conn.setConnTime(m_startTime - 5 * daySecs);
        m_manager->logConn(conn);
        logTraf(flowId, 10, 0, m_startTime - 4 * daySecs);
    }
    logClosed(2, 0, 0, m_startTime - 4 * daySecs);
    flushAged();

    setFilter({ .period = HistoryPeriod::Today });
    ASSERT_EQ(hosts(), "1");
    ASSERT_TRUE(m_model.connRowAt(0).opened);
    ASSERT_EQ(m_model.totalCount(), 1);
    ASSERT_EQ(m_model.totalBytes().inBytes, 10);

    setFilter({ .period = HistoryPeriod::Last7Days });
    ASSERT_EQ(m_model.rowCount(), 2);

    // With the other conditions
    setFilter({ .period = HistoryPeriod::Today, .inboundState = Qt::Checked });
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(ConnHistoryModelTest, filters)
{
    LogEntryConn inboundConn = makeHostConn(1, "in.com");
    inboundConn.setInbound(true);
    logShortConn(inboundConn);

    logShortConn(makeHostConn(2, {}, testParentPath));
    logShortConn(makeHostConn(3, "named.com", testParentPath));
    m_manager->logConn(makeHostConn(4, "open.com"));
    flushAged();

    const auto filterHosts = [&](ConnHistoryFilter filter) {
        filter.period = HistoryPeriod::All;
        setFilter(filter);
        return hosts();
    };

    ASSERT_EQ(filterHosts({ .onlyOpened = true }), "open.com");
    ASSERT_EQ(filterHosts({ .inboundState = Qt::Checked }), "in.com");
    ASSERT_EQ(filterHosts({ .inboundState = Qt::Unchecked }).count(','), 2);

    ASSERT_EQ(filterHosts({ .app = { .appPath = testParentPath } }), "named.com,8.8.8.8");
    ASSERT_EQ(filterHosts({ .app = { .confAppId = 12345 } }), "");

    // The address is of the host without a name
    ASSERT_EQ(filterHosts({ .hostName = "8.8.8.8" }), "8.8.8.8");
    ASSERT_EQ(filterHosts({ .hostName = "named.com" }), "named.com");
    ASSERT_EQ(filterHosts({ .hostName = "named" }), "");
}

TEST_F(ConnHistoryModelTest, textFilter)
{
    logShortConn(makeHostConn(1, "one.Example.com"));
    logShortConn(makeHostConn(2, "two_x.com", testParentPath));

    LogEntryConn conn6 = makeHostConn(3, {}, testParentPath);
    conn6.setIsIPv6(true);
    const ip6_addr_t ip6 = NetFormatUtil::textToIp6("2001:db8::1");
    conn6.setRemoteIp6ByView(NetUtil::ip6ToArrayView(ip6));
    logShortConn(conn6);
    m_manager->flush();

    const auto textHosts = [&](const QString &text) {
        setFilter({ .period = HistoryPeriod::All, .text = text });
        return hosts();
    };

    ASSERT_EQ(textHosts("example"), "one.Example.com");
    ASSERT_EQ(textHosts("  "), "[2001:db8::1],two_x.com,one.Example.com");

    // The LIKE's wildcards
    ASSERT_EQ(textHosts("two_x"), "two_x.com");
    ASSERT_EQ(textHosts("one_e"), "");
    ASSERT_EQ(textHosts("%"), "");

    // The program's name and path
    ASSERT_EQ(textHosts("zeta"), "one.Example.com");
    ASSERT_EQ(textHosts("parent.exe two"), "two_x.com");
    ASSERT_EQ(textHosts("zeta two"), "");

    // The whole address
    ASSERT_EQ(textHosts("8.8.8.8"), "two_x.com,one.Example.com");
    ASSERT_EQ(textHosts("8.8.8"), "");
    ASSERT_EQ(textHosts("2001:DB8:0::1"), "[2001:db8::1]");

    ASSERT_EQ(textHosts("/^(one|two)\\S"), "two_x.com,one.Example.com");
    ASSERT_EQ(textHosts("/^alpha$"), "[2001:db8::1],two_x.com");
    ASSERT_EQ(textHosts("/("), "");
}

TEST_F(ConnHistoryModelTest, sorting)
{
    LogEntryConn conn = makeHostConn(1, "b.com");
    conn.setRemoteIp4(0xC0A80001); // stored as negative
    logShortConn(conn, 5);

    logShortConn(makeHostConn(2, "a.com", testParentPath), 7);
    logShortConn(makeHostConn(3, {}), 6);
    m_manager->flush();

    const auto sortedHosts = [&](ConnHistoryColumn column, Qt::SortOrder order) {
        m_model.sort(int(column), order);
        return hosts();
    };

    ASSERT_EQ(sortedHosts(ConnHistoryColumn::Download, Qt::DescendingOrder), "a.com,8.8.8.8,b.com");
    ASSERT_EQ(sortedHosts(ConnHistoryColumn::Sum, Qt::AscendingOrder), "b.com,8.8.8.8,a.com");
    ASSERT_EQ(sortedHosts(ConnHistoryColumn::RemoteHostName, Qt::AscendingOrder),
            "a.com,b.com,8.8.8.8");
    ASSERT_EQ(sortedHosts(ConnHistoryColumn::RemoteIp, Qt::DescendingOrder), "b.com,8.8.8.8,a.com");

    // By the programs' names, not in the DB
    ASSERT_EQ(sortedHosts(ConnHistoryColumn::Program, Qt::AscendingOrder), "a.com,8.8.8.8,b.com");
    ASSERT_EQ(sortedHosts(ConnHistoryColumn::FileName, Qt::AscendingOrder), "8.8.8.8,b.com,a.com");

    m_model.sort(int(ConnHistoryColumn::Program), Qt::AscendingOrder);
    m_appInfoCache.names[testPath] = "Aaa";
    emit m_appInfoCache.cacheChanged();
    ASSERT_EQ(hosts(), "8.8.8.8,b.com,a.com");

    // Each column has its order
    for (int column = 0; column < int(ConnHistoryColumn::Count); ++column) {
        m_model.sort(column, Qt::AscendingOrder);
        ASSERT_EQ(m_model.rowCount(), 3) << column;
    }
}

TEST_F(ConnHistoryModelTest, rowsLimited)
{
    constexpr int maxCount = ConnHistoryModel::maxRowCount;

    for (int i = 1; i <= maxCount + 10; ++i) {
        logShortConn(makeFlowConn(i), i);
    }
    m_manager->flush();

    m_model.sort(int(ConnHistoryColumn::Download), Qt::DescendingOrder);
    ASSERT_EQ(m_model.rowCount(), maxCount);
    ASSERT_EQ(m_model.totalCount(), maxCount + 10);
    ASSERT_EQ(m_model.connRowAt(0).bytes.inBytes, maxCount + 10);
    ASSERT_EQ(m_model.connRowAt(maxCount - 1).bytes.inBytes, 11);
}

TEST_F(ConnHistoryModelTest, reloading)
{
    int reloadCount = 0;
    QObject::connect(&m_model, &HistoryModel::rowsReloaded, [&] { ++reloadCount; });

    logShortConn(makeHostConn(1, "a.com"));
    m_manager->flush();
    ASSERT_EQ(m_model.rowCount(), 0);

    emit m_manager->historyChanged();
    ASSERT_EQ(hosts(), "a.com");
    ASSERT_EQ(reloadCount, 1);

    // The hidden tab's model is loaded by its activation
    m_model.setActive(false);
    logShortConn(makeHostConn(2, "b.com"));
    m_manager->flush();
    emit m_manager->historyChanged();
    ASSERT_EQ(hosts(), "a.com");

    m_model.setActive(true);
    ASSERT_EQ(hosts(), "b.com,a.com");
}

TEST_F(ConnHistoryModelTest, rowIdsNotReused)
{
    logShortConn(makeHostConn(1, "a.com"));
    m_manager->flush();
    m_model.reset();

    const auto oldIds = m_model.idsByRows({ 0 });
    const qint64 oldConnId = m_model.connRowAt(0).connId;
    ASSERT_EQ(m_model.rowsByIds(oldIds).size(), 1);

    // Another connection has the same rowid
    ASSERT_TRUE(m_manager->clearHistory());
    logShortConn(makeHostConn(2, "b.com"));
    m_manager->flush();
    m_model.reset();

    ASSERT_EQ(m_model.connRowAt(0).connId, oldConnId);
    ASSERT_TRUE(m_model.rowsByIds(oldIds).isEmpty());
}

TEST_F(ConnHistoryModelTest, clientModel)
{
    ConnTrafManagerRpc client(m_dir.filePath("client.stat-history"));
    client.setUp();
    m_ioc.set<ConnTrafManager>(client);

    ConnHistoryModel model;
    model.initialize();
    model.setActive(true);
    ASSERT_FALSE(model.isDbOpened());
    ASSERT_EQ(model.rowCount(), 0);

    // The service enables the history
    ConnTrafManager manager(client.sqliteDb()->filePath());
    manager.setUp();
    manager.logConn(makeHostConn(1, "a.com"));
    manager.tearDown();

    model.sort(int(ConnHistoryColumn::Program), Qt::AscendingOrder);
    emit client.historyChanged();
    ASSERT_TRUE(model.isDbOpened());
    ASSERT_EQ(model.rowCount(), 1);
}
