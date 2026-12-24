#pragma once

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>

#include <memory>
#include <optional>
#include <utility>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <fortsettings.h>
#include <rpc/conntrafmanagerrpc.h>
#include <stat/conntrafids.h>
#include <stat/conntrafmanager.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/osutil.h>

#include <inifilesettings.h>

#include "tst_activity.h"

// With the test's table of the system's TCP connections
class TestConnTrafManager : public ConnTrafManager
{
public:
    using ConnTrafManager::ConnTrafManager;
    using ConnTrafManager::isFlushTimerActive;

    std::optional<QSet<TcpConn>> tcpConns = QSet<TcpConn>(); // none: a read error

protected:
    bool readTcpConns(QSet<TcpConn> &conns) const override
    {
        conns = tcpConns.value_or(QSet<TcpConn>());
        return tcpConns.has_value();
    }
};

TcpConn makeTcpConn(const LogEntryConn &entry)
{
    TcpConn conn(entry.isIPv6());
    conn.setLocal(entry.localIp(), entry.localPort());
    conn.setRemote(entry.remoteIp(), entry.remotePort());
    return conn;
}

class ConnTrafTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    IniOptions &ini() { return m_settings.iniOpt(); }

    QString filePath() const { return m_dir.filePath("test.stat-history"); }

    void applyIni() { emit m_confManager.iniChanged(); }

    // The service's start and stop
    void startManager();
    void restartManager();

    LogEntryConn makeFlowConn(quint64 flowId) const;

    void logConn(quint64 flowId) { m_manager->logConn(makeFlowConn(flowId)); }
    void logTraf(quint64 flowId, quint32 inBytes, quint32 outBytes, qint64 unixTime);
    void logClosed(quint64 flowId, quint32 inBytes, quint32 outBytes, qint64 unixTime);

    // The connection is opened and closed
    void logShortConn(const LogEntryConn &entry, quint32 inBytes = 1);

    // The flow lives longer than a minute
    void flushAged();

    qint64 dbValue(const char *sql) const;
    QString dbText(const char *sql) const;

    qint64 connCount() const { return dbValue("SELECT COUNT(*) FROM conn;"); }
    qint64 openCount() const { return dbValue("SELECT COUNT(*) FROM conn_flow;"); }
    qint64 inBytes() const { return dbValue("SELECT SUM(in_bytes) FROM conn;"); }
    qint64 hourInBytes() const { return dbValue("SELECT SUM(in_bytes) FROM traffic_host_hour;"); }

protected:
    // Not before the boot
    const qint64 m_startTime = DateUtil::getUnixTime();

    QTemporaryDir m_dir;

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    IniFileSettings m_settings { m_dir.filePath("test.ini") };

    std::unique_ptr<TestConnTrafManager> m_manager;
};

void ConnTrafTest::SetUp()
{
    Q_INIT_RESOURCE(stat_migrations);

    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<FortSettings>(m_settings);

    ini().setHistEnabled(true);

    startManager();
}

void ConnTrafTest::startManager()
{
    m_manager = std::make_unique<TestConnTrafManager>(filePath());
    m_manager->setUp();
}

void ConnTrafTest::restartManager()
{
    m_manager->tearDown();
    m_manager.reset();

    startManager();
}

LogEntryConn ConnTrafTest::makeFlowConn(quint64 flowId) const
{
    LogEntryConn entry = makeConn(flowId);
    entry.setInbound(false);
    entry.setConnTime(m_startTime);
    return entry;
}

void ConnTrafTest::logTraf(quint64 flowId, quint32 inBytes, quint32 outBytes, qint64 unixTime)
{
    const QByteArray data = flowTrafData({ {
            .flow_id = flowId,
            .traf = { .in_bytes = inBytes, .out_bytes = outBytes },
    } });

    m_manager->logFlowTraf(LogEntryFlowTraf(1, data.constData()), unixTime);
}

void ConnTrafTest::logClosed(quint64 flowId, quint32 inBytes, quint32 outBytes, qint64 unixTime)
{
    LogEntryFlowClosed entry(flowId);
    entry.setInBytes(inBytes);
    entry.setOutBytes(outBytes);

    m_manager->logFlowClosed(entry, unixTime);
}

void ConnTrafTest::logShortConn(const LogEntryConn &entry, quint32 inBytes)
{
    m_manager->logConn(entry);
    logClosed(entry.flowId(), inBytes, 0, entry.connTime());
}

void ConnTrafTest::flushAged()
{
    m_manager->flush();
    m_manager->flush();
}

qint64 ConnTrafTest::dbValue(const char *sql) const
{
    return DbQuery(m_manager->sqliteDb()).sql(sql).execute().toLongLong();
}

QString ConnTrafTest::dbText(const char *sql) const
{
    return DbQuery(m_manager->sqliteDb()).sql(sql).execute().toString();
}

TEST_F(ConnTrafTest, shortFlow)
{
    logConn(1);
    logTraf(1, 100, 10, m_startTime);

    // The unknown flow
    logTraf(2, 1000, 1000, m_startTime);

    // With the last bytes
    logClosed(1, 20, 2, m_startTime + 5);
    ASSERT_EQ(connCount(), 0);

    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 120);
    ASSERT_EQ(dbValue("SELECT out_bytes FROM conn;"), 12);
    ASSERT_EQ(dbValue("SELECT conn_time FROM conn;"), m_startTime);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn;"), m_startTime + 5);
    ASSERT_EQ(dbValue("SELECT process_id FROM conn;"), testPid);
    ASSERT_EQ(dbValue("SELECT remote_ip FROM conn;"), 0x08080808);
    ASSERT_EQ(dbText("SELECT remote_host FROM conn;"), "example.com");
    ASSERT_EQ(dbText("SELECT path FROM app JOIN conn USING(app_id);"), testPath);

    ASSERT_EQ(hourInBytes(), 120);
    ASSERT_EQ(dbValue("SELECT out_bytes FROM traffic_host_hour;"), 12);
    ASSERT_EQ(dbValue("SELECT port FROM traffic_host_hour;"), 443);
    ASSERT_EQ(
            dbText("SELECT name FROM host JOIN traffic_host_hour USING(host_id);"), "example.com");

    // Written once
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(hourInBytes(), 120);
}

TEST_F(ConnTrafTest, longFlow)
{
    logConn(1);
    logTraf(1, 100, 10, m_startTime);

    m_manager->flush();
    ASSERT_EQ(connCount(), 0);

    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 100);

    logTraf(1, 20, 2, m_startTime + 60);
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 120);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn;"), m_startTime + 60);

    logClosed(1, 3, 0, m_startTime + 90);
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 123);
    ASSERT_EQ(hourInBytes(), 123);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn;"), m_startTime + 90);
}

TEST_F(ConnTrafTest, connLoggedAgain)
{
    logConn(1);
    logTraf(1, 100, 10, m_startTime);
    flushAged();

    LogEntryConn conn = makeFlowConn(1);
    conn.setConnTime(m_startTime + 30);
    conn.setRemoteHost({});
    conn.setRuleId(5);
    m_manager->logConn(conn);
    m_manager->flush();

    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(inBytes(), 100);
    ASSERT_EQ(dbValue("SELECT rule_id FROM conn;"), 5);
    ASSERT_EQ(dbValue("SELECT conn_time FROM conn;"), m_startTime);
    ASSERT_EQ(dbText("SELECT remote_host FROM conn;"), "example.com");
}

using ConnChange = void (*)(LogEntryConn &);

// To another connection
constexpr ConnChange connChanges[] = {
    [](LogEntryConn &conn) { conn.setPid(testPid + 4); },
    [](LogEntryConn &conn) { conn.setIpProto(17); },
    [](LogEntryConn &conn) { conn.setLocalIp4(0x0A000002); },
    [](LogEntryConn &conn) { conn.setLocalPort(1001); },
    [](LogEntryConn &conn) { conn.setRemoteIp4(0x08080404); },
    [](LogEntryConn &conn) { conn.setRemotePort(80); },
};

TEST_F(ConnTrafTest, flowIdReused)
{
    qint64 count = 0;

    // The closed flow isn't written yet, or it has its row
    for (const bool hasRow : { false, true }) {
        for (const ConnChange connChange : connChanges) {
            logConn(1);
            logTraf(1, 100, 0, m_startTime);
            if (hasRow) {
                flushAged();
                ASSERT_EQ(connCount(), count + 1);
            }
            logClosed(1, 20, 0, m_startTime + 5);

            LogEntryConn conn = makeFlowConn(1);
            conn.setConnTime(m_startTime + 10);
            connChange(conn);
            m_manager->logConn(conn);
            logTraf(1, 7, 0, m_startTime + 20);
            flushAged();

            count += 2;
            ASSERT_EQ(connCount(), count);
            ASSERT_EQ(openCount(), 1);
            ASSERT_EQ(dbValue("SELECT conn_time FROM conn JOIN conn_flow USING(conn_id);"),
                    m_startTime + 10);
            ASSERT_EQ(dbValue("SELECT in_bytes FROM conn JOIN conn_flow USING(conn_id);"), 7);

            logClosed(1, 1, 0, m_startTime + 30);
            m_manager->flush();
            ASSERT_EQ(connCount(), count);
            ASSERT_EQ(openCount(), 0);
            ASSERT_EQ(dbValue("SELECT COUNT(*) FROM conn WHERE in_bytes = 120 AND end_time ="
                              " conn_time + 5;"),
                    count / 2);
            ASSERT_EQ(inBytes(), count / 2 * 128);
            ASSERT_EQ(hourInBytes(), count / 2 * 128);
        }
    }
}

TEST_F(ConnTrafTest, flowIdReusedTwice)
{
    // The waited host name is of the replaced flow too
    for (int i = 1; i <= 3; ++i) {
        LogEntryConn conn = makeFlowConn(1);
        conn.setLocalPort(1000 + i);
        conn.setRemoteHost({});
        logShortConn(conn, i);
    }
    m_manager->updateConnHost(makeFlowConn(1).remoteIpKey(), "late.com");

    // A failed write keeps them
    SqliteDb *db = m_manager->sqliteDb();
    ASSERT_TRUE(db->execute("CREATE TRIGGER fail_hour BEFORE INSERT ON traffic_host_hour"
                            "  BEGIN SELECT RAISE(ROLLBACK, 'test'); END;"));
    m_manager->flush();
    ASSERT_EQ(connCount(), 0);

    ASSERT_TRUE(db->execute("DROP TRIGGER fail_hour;"));
    m_manager->flush();
    ASSERT_EQ(connCount(), 3);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 6);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM conn WHERE remote_host = 'late.com';"), 3);

    // Written once
    m_manager->flush();
    ASSERT_EQ(connCount(), 3);
}

TEST_F(ConnTrafTest, flowIdReusedWithoutClosing)
{
    qint64 count = 0;

    // The opened flow isn't written yet, or it has its row, or it's of the previous run
    for (const int step : { 0, 1, 2 }) {
        for (const ConnChange connChange : connChanges) {
            logConn(1);
            logTraf(1, 100, 0, m_startTime + 5);
            if (step == 1) {
                flushAged();
            } else if (step == 2) {
                restartManager();
            }

            LogEntryConn conn = makeFlowConn(1);
            conn.setConnTime(m_startTime + 10);
            connChange(conn);
            m_manager->logConn(conn);
            logTraf(1, 7, 0, m_startTime + 20);
            flushAged();

            count += 2;
            ASSERT_EQ(connCount(), count);
            ASSERT_EQ(openCount(), 1);
            ASSERT_EQ(dbValue("SELECT conn_time FROM conn JOIN conn_flow USING(conn_id);"),
                    m_startTime + 10);
            ASSERT_EQ(dbValue("SELECT in_bytes FROM conn JOIN conn_flow USING(conn_id);"), 7);

            logClosed(1, 1, 0, m_startTime + 30);
            m_manager->flush();
            ASSERT_EQ(openCount(), 0);
            ASSERT_EQ(dbValue("SELECT COUNT(*) FROM conn WHERE in_bytes = 100 AND end_time ="
                              " conn_time + 5;"),
                    count / 2);
            ASSERT_EQ(inBytes(), count / 2 * 108);
            ASSERT_EQ(hourInBytes(), count / 2 * 108);
        }
    }
}

TEST_F(ConnTrafTest, flowIdReusedBySkippedConn)
{
    LogEntryConn conn = makeFlowConn(1);
    conn.setRemoteIp4(0x7F000001);
    conn.setLoopback(true);

    for (const bool isRestarted : { false, true }) {
        logConn(1);
        logTraf(1, 100, 0, m_startTime + 5);
        if (isRestarted) {
            restartManager();
        }

        // Its traffic isn't of the previous connection
        m_manager->logConn(conn);
        logTraf(1, 7, 0, m_startTime + 20);
        logClosed(1, 1, 0, m_startTime + 30);
        m_manager->flush();
        ASSERT_EQ(openCount(), 0);
        ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime + 5);
    }

    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(inBytes(), 200);
    ASSERT_EQ(hourInBytes(), 200);
}

TEST_F(ConnTrafTest, closedConnLoggedAgain)
{
    // Its row isn't written yet, or it's written
    for (int count = 1; count <= 2; ++count) {
        logConn(1);
        logTraf(1, 100, 0, m_startTime);
        if (count == 2) {
            flushAged();
        }
        logClosed(1, 20, 0, m_startTime + 5);

        logConn(1);
        logTraf(1, 7, 0, m_startTime + 10);
        flushAged();
        ASSERT_EQ(connCount(), count);
        ASSERT_EQ(openCount(), 1);
        ASSERT_EQ(inBytes(), count * 127);

        logClosed(1, 0, 0, m_startTime + 10);
        m_manager->flush();
        ASSERT_EQ(openCount(), 0);
    }
}

TEST_F(ConnTrafTest, trafficByHours)
{
    logConn(1);
    logTraf(1, 100, 0, m_startTime);

    // The previous hour's traffic is written to its hour
    logTraf(1, 20, 0, m_startTime + 3600);
    m_manager->flush();

    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(inBytes(), 120);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM traffic_host_hour;"), 2);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_host_hour ORDER BY traf_time;"), 100);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_host_hour ORDER BY traf_time DESC;"), 20);
    ASSERT_EQ(dbValue("SELECT MIN(traf_time) FROM traffic_host_hour;"), m_startTime / 3600);
    ASSERT_EQ(dbValue("SELECT traf_time FROM host;"), m_startTime / 3600 + 1);
}

TEST_F(ConnTrafTest, inboundPort)
{
    LogEntryConn conn = makeFlowConn(1);
    conn.setInbound(true);
    conn.setRemoteHost({});
    logShortConn(conn);
    m_manager->flush();

    ASSERT_EQ(dbValue("SELECT port FROM traffic_host_hour;"), 1000);
    ASSERT_EQ(dbText("SELECT name FROM host;"), "8.8.8.8");
    ASSERT_EQ(dbValue("SELECT remote_host IS NULL FROM conn;"), 1);
}

TEST_F(ConnTrafTest, lateHostName)
{
    LogEntryConn conn = makeFlowConn(1);
    conn.setRemoteHost({});
    m_manager->logConn(conn);

    m_manager->updateConnHost(conn.remoteIpKey(), "late.com");

    // Nobody waits for it
    m_manager->updateConnHost(conn.remoteIpKey(), "other.com");

    logClosed(1, 1, 0, m_startTime);
    m_manager->flush();

    ASSERT_EQ(dbText("SELECT remote_host FROM conn;"), "late.com");
    ASSERT_EQ(dbText("SELECT name FROM host;"), "late.com");
}

TEST_F(ConnTrafTest, skippedConns)
{
    LogEntryConn loopback = makeFlowConn(1);
    loopback.setLoopback(true);
    logShortConn(loopback);

    LogEntryConn proxied = makeFlowConn(2);
    proxied.setProxied(true);
    logShortConn(proxied);

    LogEntryConn localNet = makeFlowConn(3);
    localNet.setLocalNet(true);
    logShortConn(localNet);

    m_manager->flush();
    ASSERT_EQ(connCount(), 0);

    ini().setHistLocalNet(true);
    applyIni();

    logShortConn(localNet);
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(dbValue("SELECT local_net FROM conn;"), 1);
}

TEST_F(ConnTrafTest, processExited)
{
    logConn(1);
    logTraf(1, 100, 0, m_startTime);

    const quint32 procTrafBytes[] = { testPid | 1, 0, 0 };
    m_manager->logStatTraf(LogEntryStatTraf(1, procTrafBytes));

    // The closing comes later
    logClosed(1, 20, 0, m_startTime);

    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 120);
}

TEST_F(ConnTrafTest, serviceRestarted)
{
    logConn(1);
    logConn(2);
    logTraf(1, 100, 0, m_startTime);

    // The young flows are written by the stop
    restartManager();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 2);

    // The flow continues its row
    LogEntryConn conn = makeFlowConn(1);
    conn.setConnTime(m_startTime + 10);
    m_manager->logConn(conn);
    logClosed(1, 20, 0, m_startTime + 20);

    // The flow isn't logged again
    logClosed(2, 0, 0, m_startTime + 30);

    m_manager->flush();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 120);
    ASSERT_EQ(hourInBytes(), 120);
    ASSERT_EQ(dbValue("SELECT MAX(conn_time) FROM conn;"), m_startTime);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn ORDER BY end_time;"), m_startTime + 20);
    ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime + 30);
}

TEST_F(ConnTrafTest, closedWithoutService)
{
    const auto makeProtoConn = [&](quint64 flowId, quint8 ipProto) {
        LogEntryConn conn = makeFlowConn(flowId);
        conn.setIpProto(ipProto);
        conn.setLocalPort(1000 + flowId);
        return conn;
    };

    const LogEntryConn conn2 = makeProtoConn(2, 6);

    LogEntryConn conn3 = makeProtoConn(3, 6);
    conn3.setIsIPv6(true);
    conn3.setLocalIp6ByView(NetUtil::ip6ToArrayView(NetFormatUtil::textToIp6("2001:db8::1")));
    conn3.setRemoteIp6ByView(NetUtil::ip6ToArrayView(NetFormatUtil::textToIp6("2001:db8::2")));

    // The flows 1 - 3 are of TCP, 4 and 5 are of UDP
    for (const LogEntryConn &conn :
            { makeProtoConn(1, 6), conn2, conn3, makeProtoConn(4, 17), makeProtoConn(5, 17) }) {
        m_manager->logConn(conn);
        logTraf(conn.flowId(), 100, 0, m_startTime + conn.flowId());
    }
    restartManager();
    ASSERT_EQ(openCount(), 5);

    // The flow 1 is closed while the service is stopped, the others may be idle
    m_manager->tcpConns = { makeTcpConn(conn2), makeTcpConn(conn3) };

    m_manager->flush();
    ASSERT_EQ(openCount(), 4);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM conn_flow WHERE flow_id = 1;"), 0);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn WHERE local_port = 1001;"), m_startTime + 1);

    // The idle UDP flow 5 is timed out by the next flush, the flow 4 has a traffic
    m_manager->logConn(makeProtoConn(4, 17));
    m_manager->flush();
    ASSERT_EQ(dbText("SELECT group_concat(flow_id) FROM"
                     " (SELECT flow_id FROM conn_flow ORDER BY flow_id);"),
            "2,3,4");
    ASSERT_EQ(dbValue("SELECT end_time FROM conn WHERE local_port = 1005;"), m_startTime + 5);

    // The idle TCP ones continue their rows
    m_manager->logConn(conn2);
    logTraf(2, 7, 0, m_startTime + 20);
    logClosed(3, 0, 0, m_startTime + 30);
    flushAged();
    ASSERT_EQ(connCount(), 5);
    ASSERT_EQ(openCount(), 2);
    ASSERT_EQ(inBytes(), 507);
    ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime + 30);

    // The closed ones are deleted by the limits: all but the last row, which may be an opened one
    ini().setHistConnKeepCount(1);
    applyIni();
    m_manager->flush();
    ASSERT_EQ(openCount(), 2);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM conn WHERE conn_id NOT IN"
                      " (SELECT conn_id FROM conn_flow)"
                      " AND conn_id < (SELECT MAX(conn_id) FROM conn);"),
            0);
}

TEST_F(ConnTrafTest, tcpTableReadError)
{
    for (const quint8 ipProto : { 6, 17 }) {
        LogEntryConn conn = makeFlowConn(ipProto);
        conn.setIpProto(ipProto);
        m_manager->logConn(conn);
    }
    restartManager();
    ASSERT_EQ(openCount(), 2);

    m_manager->tcpConns = {};
    m_manager->flush();
    ASSERT_EQ(openCount(), 2);

    // The UDP flow doesn't depend on the table
    m_manager->flush();
    ASSERT_EQ(dbText("SELECT group_concat(flow_id) FROM conn_flow;"), "6");

    m_manager->tcpConns = QSet<TcpConn>();
    m_manager->flush();
    ASSERT_EQ(openCount(), 0);
}

TEST_F(ConnTrafTest, windowsRebooted)
{
    const qint64 oldTime = OsUtil::bootTime().toSecsSinceEpoch() - 100;

    LogEntryConn conn = makeFlowConn(1);
    conn.setConnTime(oldTime);
    m_manager->logConn(conn);
    logTraf(1, 100, 0, oldTime + 10);

    restartManager();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(dbValue("SELECT end_time FROM conn;"), oldTime + 10);

    // Another flow has the same id
    logConn(1);
    logClosed(1, 20, 0, m_startTime);
    m_manager->flush();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM conn ORDER BY conn_id;"), 100);
}

TEST_F(ConnTrafTest, hostsLimited)
{
    constexpr int maxCount = ConnTrafIds::MaxAppHostCount;

    const auto logHosts = [&](int from, int count) {
        for (int i = from; i < from + count; ++i) {
            LogEntryConn conn = makeFlowConn(i + 1);
            conn.setRemoteHost(QString::number(i));
            conn.setRemotePort(i + 1);
            logShortConn(conn);
        }
        m_manager->flush();
    };

    const auto otherValue = [&](const char *column) {
        return dbValue(
                QByteArray("SELECT ") + column + " FROM traffic_host_hour WHERE host_id = 0;");
    };

    logHosts(0, maxCount - 1);
    ASSERT_EQ(otherValue("COUNT(*)"), 0);

    // The hour's hosts are read after the restart
    restartManager();
    logHosts(maxCount - 1, 4);

    ASSERT_EQ(connCount(), maxCount + 3);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM host;"), maxCount);
    ASSERT_EQ(otherValue("COUNT(*)"), 1);
    ASSERT_EQ(otherValue("SUM(in_bytes)"), 3);
    ASSERT_EQ(otherValue("port"), 0);

    // The hour's known hosts stay known
    logHosts(0, 2);
    ASSERT_EQ(otherValue("SUM(in_bytes)"), 3);

    // Another program has its own limit
    LogEntryConn conn = makeFlowConn(1);
    conn.setKernelPath(testParentPath);
    conn.setRemoteHost("other");
    logShortConn(conn);
    m_manager->flush();
    ASSERT_EQ(otherValue("SUM(in_bytes)"), 3);
}

TEST_F(ConnTrafTest, historyDisabled)
{
    logConn(1);
    logTraf(1, 100, 0, m_startTime);

    ini().setHistEnabled(false);
    applyIni();

    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 100);

    logTraf(1, 100, 0, m_startTime);
    logShortConn(makeFlowConn(2));
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(inBytes(), 100);

    // No file by default
    const QString filePath = m_dir.filePath("off.stat-history");
    TestConnTrafManager manager(filePath);
    manager.setUp();
    ASSERT_FALSE(manager.isFlushTimerActive());
    manager.logConn(makeFlowConn(1));
    manager.flush();
    manager.tearDown();
    ASSERT_FALSE(FileUtil::fileExists(filePath));
}

TEST_F(ConnTrafTest, failedOpening)
{
    logConn(1);
    logTraf(1, 100, 0, m_startTime);
    m_manager->tearDown();
    m_manager.reset();

    // The file can't be created without its folder
    const QString dirPath = m_dir.filePath("later");
    const QString laterPath = dirPath + "/test.stat-history";

    m_manager = std::make_unique<TestConnTrafManager>(laterPath);
    m_manager->setUp();
    ASSERT_FALSE(m_manager->sqliteDb()->isOpened());
    logShortConn(makeFlowConn(2));

    applyIni();
    ASSERT_FALSE(m_manager->sqliteDb()->isOpened());

    // It's opened by the next options' change
    ASSERT_TRUE(QDir().mkpath(dirPath));
    ASSERT_TRUE(QFile::copy(filePath(), laterPath));
    applyIni();
    ASSERT_TRUE(m_manager->sqliteDb()->isOpened());
    ASSERT_EQ(connCount(), 1);

    // The previous run's connection is continued
    logConn(1);
    logTraf(1, 20, 0, m_startTime + 10);
    flushAged();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(inBytes(), 120);

    // It isn't restored again
    applyIni();
    flushAged();
    ASSERT_EQ(openCount(), 1);
}

TEST_F(ConnTrafTest, openingRetried)
{
    const QString dirPath = m_dir.filePath("later");

    m_manager = std::make_unique<TestConnTrafManager>(dirPath + "/test.stat-history");
    m_manager->setUp();
    ASSERT_FALSE(m_manager->sqliteDb()->isOpened());
    ASSERT_TRUE(m_manager->isFlushTimerActive());

    m_manager->flush();
    ASSERT_FALSE(m_manager->sqliteDb()->isOpened());
    ASSERT_TRUE(m_manager->isFlushTimerActive());

    // Not for the disabled history
    ini().setHistEnabled(false);
    applyIni();
    ASSERT_FALSE(m_manager->isFlushTimerActive());

    ini().setHistEnabled(true);
    applyIni();
    ASSERT_TRUE(m_manager->isFlushTimerActive());

    // It's opened by the timer
    ASSERT_TRUE(QDir().mkpath(dirPath));
    m_manager->flush();
    ASSERT_TRUE(m_manager->sqliteDb()->isOpened());
    ASSERT_TRUE(m_manager->isFlushTimerActive());

    logShortConn(makeFlowConn(1), 100);
    m_manager->flush();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(inBytes(), 100);
}

TEST_F(ConnTrafTest, oldRowsDeleted)
{
    constexpr qint64 daySecs = 24 * 3600;

    const auto logOldConn = [&](quint64 flowId, int days, bool closed = true) {
        LogEntryConn conn = makeFlowConn(flowId);
        conn.setConnTime(m_startTime - days * daySecs);
        conn.setRemoteHost(QString::number(days));
        conn.setKernelPath(QString::number(days));

        m_manager->logConn(conn);
        logTraf(flowId, 1, 0, conn.connTime());
        if (closed) {
            logClosed(flowId, 0, 0, conn.connTime());
        }
    };

    // The limits are checked once an hour
    ini().setHistConnKeepDays(-1);
    ini().setHistTrafKeepDays(-1);
    applyIni();

    logOldConn(1, 400);
    logOldConn(2, 390);
    logOldConn(3, 40, /*closed=*/false);
    logOldConn(4, 35);
    logOldConn(5, 1);
    flushAged();
    ASSERT_EQ(connCount(), 5);
    ASSERT_EQ(openCount(), 1);

    ini().setHistConnKeepDays(DEFAULT_HIST_CONN_KEEP_DAYS);
    ini().setHistTrafKeepDays(DEFAULT_HIST_TRAF_KEEP_DAYS);
    applyIni();

    // The first flush deletes the oldest hours only
    m_manager->flush();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM traffic_host_hour;"), 4);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM host;"), 5);

    flushAged();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM traffic_host_hour;"), 3);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM host;"), 3);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 3);
}

TEST_F(ConnTrafTest, excessConnsDeleted)
{
    logConn(1);
    flushAged();

    for (int i = 2; i <= 10; ++i) {
        logShortConn(makeFlowConn(i));
    }

    ini().setHistConnKeepCount(3);
    applyIni();
    m_manager->flush();

    // The opened one is kept
    ASSERT_EQ(connCount(), 4);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(dbValue("SELECT MIN(conn_id) FROM conn;"), 1);
    ASSERT_EQ(dbValue("SELECT MAX(conn_id) FROM conn;"), 10);
}

TEST_F(ConnTrafTest, failedWrite)
{
    SqliteDb *db = m_manager->sqliteDb();

    ASSERT_TRUE(db->execute("CREATE TRIGGER fail_hour BEFORE INSERT ON traffic_host_hour"
                            "  BEGIN SELECT RAISE(ROLLBACK, 'test'); END;"));

    logConn(1);
    logTraf(1, 100, 0, m_startTime);
    logShortConn(makeFlowConn(2), 20);
    flushAged();
    ASSERT_EQ(connCount(), 0);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 0);

    // The rows are written once
    ASSERT_TRUE(db->execute("DROP TRIGGER fail_hour;"));
    flushAged();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 120);
    ASSERT_EQ(hourInBytes(), 120);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 1);
}

TEST_F(ConnTrafTest, historyCleared)
{
    logConn(1);
    logConn(2);
    logTraf(1, 100, 0, m_startTime);
    restartManager();

    // The flow 1 is logged again, the flow 2 isn't
    logConn(1);
    logShortConn(makeFlowConn(3), 20);

    ASSERT_TRUE(m_manager->clearHistory());
    ASSERT_EQ(connCount(), 0);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM traffic_host_hour;"), 0);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM host;"), 0);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 0);

    // The deleted rows' ids are used anew by other connections
    logShortConn(makeFlowConn(4), 1);
    logClosed(2, 50, 0, m_startTime + 50);
    m_manager->flush();
    ASSERT_EQ(inBytes(), 1);
    ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime);

    // The opened one is continued by its further traffic
    logTraf(1, 7, 0, m_startTime);
    flushAged();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 8);
    ASSERT_EQ(hourInBytes(), 8);
}

TEST_F(ConnTrafTest, clearedConnsWaitForTraffic)
{
    for (int i = 1; i <= 4; ++i) {
        logConn(i);
        logTraf(i, 100, 0, m_startTime);
    }

    ASSERT_TRUE(m_manager->clearHistory());

    // The flow 1 is idle, 2 is logged again, 3 is closed, 4 is closed with its last bytes
    logConn(2);
    logClosed(3, 0, 0, m_startTime + 1);
    logClosed(4, 5, 0, m_startTime + 1);
    flushAged();
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(inBytes(), 5);

    // The idle ones aren't written by the stop too
    m_manager->tearDown();
    ASSERT_EQ(connCount(), 1);

    logTraf(1, 7, 0, m_startTime + 2);
    logTraf(3, 7, 0, m_startTime + 2);
    m_manager->flush();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 12);

    // The written one is closed without traffic
    logClosed(1, 0, 0, m_startTime + 3);
    m_manager->flush();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 0);
    ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime + 3);

    // The same for a program's clearing
    ASSERT_TRUE(m_manager->clearAppHistory(makeFlowConn(1).path()));
    logTraf(2, 9, 0, m_startTime + 4);
    m_manager->flush();
    ASSERT_TRUE(m_manager->clearAppHistory(makeFlowConn(1).path()));
    logConn(2);
    flushAged();
    ASSERT_EQ(connCount(), 0);
}

TEST_F(ConnTrafTest, clearedConnsKeepStartTime)
{
    const QString appPath = makeFlowConn(1).path();

    const auto logConnAgain = [&](quint64 flowId) {
        LogEntryConn conn = makeFlowConn(flowId);
        conn.setConnTime(m_startTime + 10);
        m_manager->logConn(conn);
    };

    for (const bool byApp : { false, true }) {
        const auto clear = [&] {
            return byApp ? m_manager->clearAppHistory(appPath) : m_manager->clearHistory();
        };

        logConn(1);
        logConn(2);
        restartManager();
        ASSERT_EQ(openCount(), 2);

        // The flow 1 is logged again before the clearing, the flow 2 after it
        logConnAgain(1);
        ASSERT_TRUE(clear());
        logConnAgain(2);

        // They wait for the traffic
        flushAged();
        ASSERT_EQ(connCount(), 0);

        logTraf(1, 7, 0, m_startTime + 20);
        logTraf(2, 8, 0, m_startTime + 20);
        m_manager->flush();
        ASSERT_EQ(connCount(), 2);
        ASSERT_EQ(openCount(), 2);
        ASSERT_EQ(inBytes(), 15);
        ASSERT_EQ(dbValue("SELECT MIN(conn_time) FROM conn;"), m_startTime);
        ASSERT_EQ(dbValue("SELECT MAX(conn_time) FROM conn;"), m_startTime);

        logClosed(1, 0, 0, m_startTime + 30);
        logClosed(2, 0, 0, m_startTime + 30);
        m_manager->flush();
        ASSERT_EQ(openCount(), 0);
        ASSERT_TRUE(m_manager->clearHistory());
    }
}

TEST_F(ConnTrafTest, appHistoryCleared)
{
    const auto makeOtherConn = [&](quint64 flowId) {
        LogEntryConn conn = makeFlowConn(flowId);
        conn.setKernelPath(testParentPath);
        return conn;
    };

    LogEntryConn hostConn = makeFlowConn(1);
    hostConn.setRemoteHost("own.example.com");
    logShortConn(hostConn, 100);

    logConn(2);
    logConn(3);
    m_manager->logConn(makeOtherConn(4));
    logTraf(4, 10, 0, m_startTime);
    restartManager();

    logConn(2);
    m_manager->logConn(makeOtherConn(4));
    ASSERT_EQ(connCount(), 4);
    ASSERT_EQ(openCount(), 3);

    const QString appPath = makeFlowConn(1).path();
    ASSERT_FALSE(m_manager->clearAppHistory("unknown"));
    ASSERT_EQ(connCount(), 4);

    ASSERT_TRUE(m_manager->clearAppHistory(appPath));
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(openCount(), 1);
    ASSERT_EQ(inBytes(), 10);
    ASSERT_EQ(hourInBytes(), 10);
    ASSERT_EQ(dbText("SELECT path FROM app;"), makeOtherConn(4).path());
    ASSERT_EQ(dbText("SELECT group_concat(name) FROM host;"), "example.com");

    // The previous run's flow has no row, the other program's one is continued
    logClosed(3, 0, 0, m_startTime + 50);
    logTraf(2, 7, 0, m_startTime);
    logTraf(4, 1, 0, m_startTime);
    flushAged();
    ASSERT_EQ(connCount(), 2);
    ASSERT_EQ(openCount(), 2);
    ASSERT_EQ(inBytes(), 18);
    ASSERT_EQ(hourInBytes(), 18);
    ASSERT_EQ(dbValue("SELECT MAX(end_time) FROM conn;"), m_startTime);
}

TEST_F(ConnTrafTest, excessConnsDeletedAfterAppCleared)
{
    // The other program's connections are 3 - 8
    for (int i = 1; i <= 10; ++i) {
        LogEntryConn conn = makeFlowConn(i);
        conn.setLocalPort(i);
        if (i >= 3 && i <= 8) {
            conn.setKernelPath(testParentPath);
        }
        logShortConn(conn);
        m_manager->flush(); // the rows in the order of the flows
    }

    LogEntryConn otherConn = makeFlowConn(1);
    otherConn.setKernelPath(testParentPath);
    ASSERT_TRUE(m_manager->clearAppHistory(otherConn.path()));
    ASSERT_EQ(connCount(), 4);

    // The newest rows are kept, not the last ids
    ini().setHistConnKeepCount(3);
    applyIni();
    m_manager->flush();
    ASSERT_EQ(dbText("SELECT group_concat(local_port) FROM"
                     " (SELECT local_port FROM conn ORDER BY conn_id);"),
            "2,9,10");

    // Fewer rows than the limit
    ini().setHistConnKeepCount(4);
    applyIni();
    m_manager->flush();
    ASSERT_EQ(connCount(), 3);
}

TEST_F(ConnTrafTest, inheritingAppCleared)
{
    LogEntryConn conn = makeFlowConn(1);
    conn.setInherited(true);
    conn.setInheritKernelPath(testParentPath);
    logShortConn(conn);

    LogEntryConn parentConn = makeFlowConn(2);
    parentConn.setKernelPath(testParentPath);
    logShortConn(parentConn);
    m_manager->flush();

    // The program is still of the other's inherited connection
    ASSERT_TRUE(m_manager->clearAppHistory(parentConn.path()));
    ASSERT_EQ(connCount(), 1);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 2);

    ASSERT_TRUE(m_manager->clearAppHistory(conn.path()));
    ASSERT_EQ(connCount(), 0);
    ASSERT_EQ(dbValue("SELECT COUNT(*) FROM app;"), 0);
}

TEST_F(ConnTrafTest, clearedFileShrunk)
{
    for (int i = 1; i <= 2000; ++i) {
        logShortConn(makeFlowConn(i));
    }
    m_manager->flush();

    const qint64 pageCount = dbValue("PRAGMA page_count;");

    ASSERT_TRUE(m_manager->clearAppHistory(makeFlowConn(1).path()));
    ASSERT_LT(dbValue("PRAGMA page_count;"), pageCount / 2);
}

TEST_F(ConnTrafTest, historyChangedSignal)
{
    int changedCount = 0;
    QObject::connect(m_manager.get(), &ConnTrafManager::historyChanged, [&] { ++changedCount; });

    const auto takeChangedCount = [&] {
        QEventLoop loop;
        QTimer::singleShot(700, &loop, &QEventLoop::quit);
        loop.exec();
        return std::exchange(changedCount, 0);
    };

    m_manager->flush();
    ASSERT_EQ(takeChangedCount(), 0);

    logShortConn(makeFlowConn(1));
    m_manager->flush();
    ASSERT_EQ(takeChangedCount(), 1);

    // The write and the clearing at once
    logShortConn(makeFlowConn(2));
    ASSERT_TRUE(m_manager->clearHistory());
    ASSERT_EQ(takeChangedCount(), 1);
}

TEST_F(ConnTrafTest, clientOpensCreatedFile)
{
    m_manager->tearDown();
    m_manager.reset();
    FileUtil::removeFilesByPrefix(filePath());

    ConnTrafManagerRpc client(filePath());
    client.setUp();
    ASSERT_FALSE(client.sqliteDb()->isOpened());
    ASSERT_FALSE(FileUtil::fileExists(filePath()));

    startManager();
    logShortConn(makeFlowConn(1));
    m_manager->flush();

    // By the service's signal, before the client's other receivers
    qint64 count = -1;
    QObject::connect(&client, &ConnTrafManager::historyChanged, [&] {
        count = DbQuery(client.sqliteDb()).sql("SELECT COUNT(*) FROM conn;").execute().toLongLong();
    });
    emit client.historyChanged();
    ASSERT_EQ(count, 1);

    // The clearing in the service is seen by the opened client
    ASSERT_TRUE(m_manager->clearHistory());
    emit client.historyChanged();
    ASSERT_EQ(count, 0);
}
