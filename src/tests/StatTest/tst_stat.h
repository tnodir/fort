#pragma once

#include <QDebug>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTemporaryDir>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <googletest.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/firewallconf.h>
#include <fortsettings.h>
#include <log/logentryprocnew.h>
#include <log/logentrystattraf.h>
#include <stat/quotamanager.h>
#include <stat/statmanager.h>
#include <stat/statsql.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

#include <inifilesettings.h>
#include <mocks/mockappinfocache.h>
#include <mocks/mockquotamanager.h>

class StatTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

protected:
    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfTimePeriodManager m_confTimePeriodManager;
    NiceMock<MockAppInfoCache> m_appInfoCache;
    NiceMock<MockQuotaManager> m_quotaManager;
};

void StatTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<QuotaManager>(m_quotaManager);
}

namespace {

void debugProcNew(SqliteDb *sqliteDb)
{
    SqliteStmt stmt;

    ASSERT_TRUE(stmt.prepare(sqliteDb, "SELECT app_id, path FROM app;"));

    qDebug() << "> app <";
    while (stmt.step() == SqliteStmt::StepRow) {
        qDebug() << ">" << stmt.columnInt64(0) << stmt.columnText(1);
    }
    qDebug() << "--";
}

void debugStatTrafStep(SqliteDb *sqliteDb, const char *name, const char *sql)
{
    SqliteStmt stmt;

    if (!stmt.prepare(sqliteDb, sql)) {
        qWarning() << "SqliteStmt prepare error" << sql << sqliteDb->errorMessage();
        Q_UNREACHABLE();
        return;
    }

    qDebug() << '>' << name << '<';
    while (stmt.step() == SqliteStmt::StepRow) {
        const qint64 trafTime = stmt.columnInt64(1) * 3600;

        qDebug() << '>' << stmt.columnInt64(0) << QDateTime::fromSecsSinceEpoch(trafTime).toString()
                 << stmt.columnInt64(2) << stmt.columnInt64(3);
    }
    qDebug() << "--";
}

void debugStatTraf(SqliteDb *sqliteDb)
{
    debugStatTrafStep(sqliteDb, "traffic_app_hour",
            "SELECT app_id, traf_time, in_bytes, out_bytes"
            "  FROM traffic_app_hour;");
    debugStatTrafStep(sqliteDb, "traffic_app_day",
            "SELECT app_id, traf_time, in_bytes, out_bytes"
            "  FROM traffic_app_day;");
    debugStatTrafStep(sqliteDb, "traffic_app_month",
            "SELECT app_id, traf_time, in_bytes, out_bytes"
            "  FROM traffic_app_month;");

    debugStatTrafStep(sqliteDb, "traffic_hour",
            "SELECT 0, traf_time, in_bytes, out_bytes"
            "  FROM traffic_hour;");
    debugStatTrafStep(sqliteDb, "traffic_day",
            "SELECT 0, traf_time, in_bytes, out_bytes"
            "  FROM traffic_day;");
    debugStatTrafStep(sqliteDb, "traffic_month",
            "SELECT 0, traf_time, in_bytes, out_bytes"
            "  FROM traffic_month;");

    debugStatTrafStep(sqliteDb, "traffic_app_total",
            "SELECT app_id, traf_time, in_bytes, out_bytes"
            "  FROM traffic_app;");
}

// Holds the WAL's read locks of the DB's -shm file, so that no reader can start: SQLite sleeps
// ~10 seconds and returns SQLITE_PROTOCOL
class WalReadLocker
{
public:
    explicit WalReadLocker(const QString &dbFilePath)
    {
        const QString shmPath = QDir::toNativeSeparators(dbFilePath + "-shm");

        m_handle = ::CreateFileW(reinterpret_cast<LPCWSTR>(shmPath.utf16()),
                GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    ~WalReadLocker()
    {
        if (m_handle != INVALID_HANDLE_VALUE) {
            ::CloseHandle(m_handle);
        }
    }

    bool lock()
    {
        // WALINDEX_LOCK_OFFSET + WAL_READ_LOCK(0..4)
        constexpr DWORD lockOffset = 120 + 3;
        constexpr DWORD readLockCount = 5;

        for (DWORD i = 0; i < readLockCount; ++i) {
            OVERLAPPED ov = {};
            ov.Offset = lockOffset + i;

            if (!::LockFileEx(m_handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1,
                        0, &ov))
                return false;
        }
        return true;
    }

private:
    HANDLE m_handle = INVALID_HANDLE_VALUE;
};

}

TEST_F(StatTest, dbWriteRead)
{
    StatManager statManager(":memory:");

    statManager.setUp();

    const QStringList appPaths = QStringList() << "C:\\test\\test.exe"
                                               << "C:\\test\\test2.exe"
                                               << "C:\\test\\test3.exe";

    const quint16 procCount = 3;
    ASSERT_EQ(int(procCount), appPaths.size());

    // Add apps
    quint32 index = 0;
    for (const QString &appPath : appPaths) {
        LogEntryProcNew entry(++index * 10, appPath);
        entry.setInheritKernelPath(index == procCount ? appPaths[0] : QString());
        statManager.logProcNew(entry);
    }

    // The processes' paths by their Process New entries
    {
        const auto process = statManager.loggedProcess(procCount * 10);
        ASSERT_TRUE(process);
        ASSERT_EQ(process->kernelPath, appPaths[procCount - 1]);
        ASSERT_EQ(process->inheritKernelPath, appPaths[0]);

        ASSERT_FALSE(statManager.loggedProcess(1));
    }

    debugProcNew(statManager.sqliteDb());

    QElapsedTimer timer;
    timer.start();

    // Add app traffics
    {
        const quint32 trafBytes[procCount * 3] = { 10, 100, 200, 20, 300, 400, 30, 500, 600 };

        LogEntryStatTraf entry(procCount, trafBytes);
        statManager.logStatTraf(entry);
        statManager.logStatTraf(entry);
    }

    qDebug() << "elapsed>" << timer.restart() << "msec";

    // Delete apps
    {
        const quint32 trafBytes[procCount * 3] = { 11, 10, 20, 21, 30, 40, 31, 50, 60 };

        LogEntryStatTraf entry(procCount, trafBytes);
        statManager.logStatTraf(entry);
    }

    qDebug() << "elapsed>" << timer.elapsed() << "msec";

    debugStatTraf(statManager.sqliteDb());
}

TEST_F(StatTest, monthStart)
{
    const QDate d1(2018, 1, 8);
    const QDateTime dt1(d1, QTime());

    const qint32 unixHour = DateUtil::getUnixMonth(dt1.toSecsSinceEpoch(), 10);

    const QDateTime dt2 = QDateTime::fromSecsSinceEpoch(DateUtil::toUnixTime(unixHour));
    const QDate d2 = dt2.date();

    ASSERT_EQ(d2.year(), 2017);
    ASSERT_EQ(d2.month(), 12);
    ASSERT_EQ(d2.day(), 1);
}

TEST_F(StatTest, importAppIds)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    const QString backupPath = dir.filePath("backup/");
    ASSERT_TRUE(FileUtil::makePath(backupPath));

    StatManager statManager(dir.filePath("test.stat"));

    statManager.setUp();
    statManager.setActive(true);

    m_confManager.conf().setLogStat(true);

    const QString appPath = "C:\\test\\test.exe";
    const quint32 procId = 10;
    const LogEntryProcNew procEntry(procId, appPath);

    // The backup's app has another ID
    ASSERT_TRUE(statManager.logProcNew(LogEntryProcNew(procId + 1, appPath + "2")));
    ASSERT_TRUE(statManager.logProcNew(procEntry));
    const qint64 backupAppId = statManager.getAppId(appPath);
    ASSERT_TRUE(statManager.exportMasterBackup(backupPath));

    ASSERT_TRUE(statManager.clearTraffic());
    ASSERT_TRUE(statManager.logProcNew(procEntry));
    ASSERT_NE(statManager.getAppId(appPath), backupAppId);

    ASSERT_TRUE(statManager.importMasterBackup(backupPath));
    ASSERT_EQ(statManager.getAppId(appPath), backupAppId);

    // The running program's traffic is added to its imported app
    const quint32 trafBytes[3] = { procId, 100, 200 }; // pid, in, out
    ASSERT_TRUE(statManager.logStatTraf(LogEntryStatTraf(1, trafBytes)));
    ASSERT_TRUE(statManager.flushTraffic());

    const TrafBytes bytes = statManager.getTraffic(
            StatSql::sqlSelectTrafAppTotal, /*trafTime=*/1, { .appId = backupAppId });
    ASSERT_EQ(bytes.inBytes, 100);
    ASSERT_EQ(bytes.outBytes, 200);
}

TEST_F(StatTest, dbProtocolError)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    const QString filePath = dir.filePath("stat.db");

    StatManager statManager(filePath);

    statManager.setUp();
    statManager.setActive(true);

    m_confManager.conf().setLogStat(true);

    const QString appPath = "C:\\test\\test.exe";
    const quint32 procId = 10;
    const quint32 trafBytes[3] = { procId, 100, 200 }; // pid, in, out

    LogEntryProcNew procEntry(procId, appPath);
    ASSERT_TRUE(statManager.logProcNew(procEntry));

    LogEntryStatTraf trafEntry(1, trafBytes);
    ASSERT_TRUE(statManager.logStatTraf(trafEntry));
    ASSERT_TRUE(statManager.flushTraffic());

    SqliteDb *sqliteDb = statManager.sqliteDb();
    ASSERT_FALSE(sqliteDb->isProtocolBlocked());

    WalReadLocker locker(filePath);
    ASSERT_TRUE(locker.lock());

    QSignalSpy trafficAddedSpy(&statManager, &StatManager::trafficAdded);

    // The first statement waits for SQLite's retries, then the DB is blocked
    ASSERT_TRUE(statManager.logStatTraf(trafEntry));
    ASSERT_FALSE(statManager.flushTraffic());
    ASSERT_TRUE(sqliteDb->isProtocolBlocked());
    ASSERT_EQ(trafficAddedSpy.size(), 1);

    // The blocked DB fails at once, the traffic is still counted
    QElapsedTimer timer;
    timer.start();

    ASSERT_FALSE(statManager.logProcNew(LogEntryProcNew(procId + 1, appPath + "2")));
    ASSERT_TRUE(statManager.logStatTraf(trafEntry));
    ASSERT_FALSE(statManager.flushTraffic());
    ASSERT_FALSE(sqliteDb->execute("BEGIN IMMEDIATE;"));

    ASSERT_LT(timer.elapsed(), 1000);
    ASSERT_EQ(trafficAddedSpy.size(), 2);
}

class StatTrafficTest : public StatTest
{
    // Test interface
protected:
    void SetUp() override;

    bool logTraf(quint32 inBytes, qint64 unixTime);

    // The DB's value, without the pending traffic's flush
    qint64 dbValue(const char *sql);

protected:
    static constexpr quint32 procId = 10;
    static constexpr qint64 startTime = 1000 * 24 * 3600;

    const QString m_appPath = "C:\\test\\test.exe";

    QTemporaryDir m_dir;

    IniFileSettings m_settings { m_dir.filePath("test.ini") };
    StatManager m_statManager { m_dir.filePath("test.stat") };
};

void StatTrafficTest::SetUp()
{
    StatTest::SetUp();

    m_ioc.set<FortSettings>(m_settings);

    m_statManager.setUp();
    m_statManager.setActive(true);

    m_confManager.conf().setLogStat(true);

    ASSERT_TRUE(m_statManager.logProcNew(LogEntryProcNew(procId, m_appPath)));
}

bool StatTrafficTest::logTraf(quint32 inBytes, qint64 unixTime)
{
    const quint32 trafBytes[3] = { procId, inBytes, 1 }; // pid, in, out

    return m_statManager.logStatTraf(LogEntryStatTraf(1, trafBytes), unixTime);
}

qint64 StatTrafficTest::dbValue(const char *sql)
{
    return DbQuery(m_statManager.sqliteDb()).sql(sql).execute().toLongLong();
}

TEST_F(StatTrafficTest, flushPending)
{
    const char *const sqlHours = "SELECT count(*) FROM traffic_app_hour;";

    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_TRUE(logTraf(20, startTime + 1));
    ASSERT_EQ(dbValue(sqlHours), 0);

    // The previous hour's traffic is written to its hour
    ASSERT_TRUE(logTraf(3, startTime + 3600));
    ASSERT_EQ(dbValue(sqlHours), 1);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app_hour;"), 120);
    ASSERT_EQ(dbValue("SELECT traf_time FROM traffic_app_hour;"), startTime / 3600);

    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue(sqlHours), 2);
    ASSERT_EQ(dbValue("SELECT sum(in_bytes) FROM traffic_hour;"), 123);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 123);
    ASSERT_EQ(dbValue("SELECT out_bytes FROM traffic_app;"), 3);

    // The stop writes the pending traffic
    ASSERT_TRUE(logTraf(1000, startTime + 3600));
    m_statManager.setActive(false);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 1123);
}

TEST_F(StatTrafficTest, readPending)
{
    const qint64 unixTime = DateUtil::getUnixTime();

    ASSERT_TRUE(logTraf(100, unixTime));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_TRUE(logTraf(20, unixTime));

    // The day's and month's reads add the pending traffic without writing it
    ASSERT_EQ(m_statManager.getTrafficDay().inBytes, 120);
    ASSERT_EQ(m_statManager.getTrafficMonth().inBytes, 120);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_day;"), 100);

    // The pending traffic of another day and month
    ASSERT_TRUE(logTraf(3, startTime));
    ASSERT_EQ(m_statManager.getTrafficDay().inBytes, 120);
    ASSERT_EQ(m_statManager.getTrafficMonth().inBytes, 120);
}

TEST_F(StatTrafficTest, confAppId)
{
    constexpr quint32 confAppId = 5;
    constexpr quint32 parentConfAppId = 7;

    const char *const sqlConfAppId = "SELECT conf_app_id FROM app;";

    QSignalSpy appUpdatedSpy(&m_statManager, &StatManager::appUpdated);

    const auto logProc = [&](quint32 appId, const QString &inheritPath = {}) {
        LogEntryProcNew entry(procId, m_appPath);
        entry.setAppId(appId);
        entry.setInheritKernelPath(inheritPath);
        return m_statManager.logProcNew(entry);
    };

    // The program is added after its path
    ASSERT_EQ(dbValue(sqlConfAppId), 0);
    ASSERT_TRUE(logProc(confAppId));
    ASSERT_EQ(dbValue(sqlConfAppId), confAppId);
    ASSERT_EQ(appUpdatedSpy.size(), 1);

    ASSERT_TRUE(logProc(confAppId));
    ASSERT_EQ(appUpdatedSpy.size(), 1);

    // The parent's program isn't of the child's path
    ASSERT_TRUE(logProc(parentConfAppId, "C:\\test\\parent.exe"));
    ASSERT_EQ(dbValue(sqlConfAppId), confAppId);

    // The path has no program anymore
    ASSERT_TRUE(logProc(/*appId=*/0));
    ASSERT_EQ(dbValue("SELECT count(*) FROM app WHERE conf_app_id IS NULL;"), 1);
    ASSERT_EQ(appUpdatedSpy.size(), 2);

    ASSERT_TRUE(logProc(parentConfAppId, m_appPath));
    ASSERT_EQ(dbValue(sqlConfAppId), parentConfAppId);

    // The running process's removed app is created again with its program
    ASSERT_TRUE(m_statManager.deleteStatApp({ .appId = m_statManager.getAppId(m_appPath) }));
    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_EQ(dbValue(sqlConfAppId), parentConfAppId);
}

TEST_F(StatTrafficTest, programApps)
{
    constexpr quint32 confAppId = 5;
    constexpr quint32 procId2 = 20;
    constexpr quint32 otherProcId = 30;

    // Two versions of the program and another one
    const auto logProc = [&](quint32 pid, const QString &path, quint32 appId) {
        LogEntryProcNew entry(pid, path);
        entry.setAppId(appId);
        return m_statManager.logProcNew(entry);
    };

    const QString appPath2 = "C:\\test2\\test.exe";
    const QString otherPath = "C:\\test\\other.exe";

    ASSERT_TRUE(logProc(procId, m_appPath, confAppId));
    ASSERT_TRUE(logProc(procId2, appPath2, confAppId));
    ASSERT_TRUE(logProc(otherProcId, otherPath, confAppId + 1));

    const quint32 trafBytes[3 * 3] = { procId, 100, 1, procId2, 20, 2, otherProcId, 3, 3 };
    ASSERT_TRUE(m_statManager.logStatTraf(LogEntryStatTraf(3, trafBytes), startTime));
    ASSERT_TRUE(logTraf(1000, startTime + 3600));
    ASSERT_TRUE(m_statManager.flushTraffic());

    const qint32 hour = DateUtil::getUnixHour(startTime);

    const StatApp app = { .appId = m_statManager.getAppId(m_appPath) };
    const StatApp programApp = { .appId = app.appId, .confAppId = confAppId };

    const auto hourBytes = [&](const StatApp &v) {
        return m_statManager.getTraffic(StatSql::sqlSelectTrafAppHour, hour, v).inBytes;
    };

    ASSERT_EQ(hourBytes(app), 100);
    ASSERT_EQ(hourBytes(programApp), 120);

    const auto periods = m_statManager.getTrafficRange(
            StatSql::sqlSelectTrafAppHourRange, hour, hour + 1, programApp);
    ASSERT_EQ(periods.size(), 2);
    ASSERT_EQ(periods.at(0).bytes.inBytes, 1000);
    ASSERT_EQ(periods.at(1).bytes.inBytes, 120);
    ASSERT_EQ(periods.at(1).bytes.outBytes, 3);

    // The pending traffic is removed too
    ASSERT_TRUE(logTraf(1, startTime + 3600));
    ASSERT_TRUE(m_statManager.deleteStatApp(programApp));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(m_statManager.getAppId(m_appPath), -1);
    ASSERT_EQ(m_statManager.getAppId(appPath2), -1);
    ASSERT_NE(m_statManager.getAppId(otherPath), -1);
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_app_hour;"), 1);
}

TEST_F(StatTrafficTest, deleteNullApp)
{
    ASSERT_TRUE(logTraf(100, startTime));

    const qint64 appId = m_statManager.getAppId(m_appPath);
    ASSERT_TRUE(m_statManager.deleteStatApp({ .appId = appId }));

    // The removed app's id is used again
    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_EQ(m_statManager.getAppId(m_appPath), appId);

    ASSERT_FALSE(m_statManager.deleteStatApp({}));
    ASSERT_EQ(m_statManager.getAppId(m_appPath), appId);
}

TEST_F(StatTrafficTest, removePending)
{
    // The deleted program's traffic stays in the sums only
    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_TRUE(m_statManager.deleteStatApp({ .appId = m_statManager.getAppId(m_appPath) }));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_app;"), 0);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_hour;"), 100);

    // The traffic before the totals' reset isn't added after it
    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_TRUE(m_statManager.resetAppTrafTotals());
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_app;"), 1);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 0);

    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_TRUE(m_statManager.clearTraffic());
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_hour;"), 0);
}

TEST_F(StatTrafficTest, flushBusyDb)
{
    SqliteDb writer(m_statManager.sqliteDb()->filePath());
    ASSERT_TRUE(writer.open());

    ASSERT_TRUE(logTraf(100, startTime));

    // The bytes are kept till the next write
    ASSERT_TRUE(writer.beginWriteTransaction());
    ASSERT_FALSE(m_statManager.flushTraffic());
    ASSERT_TRUE(writer.commitTransaction());

    ASSERT_TRUE(logTraf(20, startTime));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 120);
}

TEST_F(StatTrafficTest, flushRolledBack)
{
    SqliteDb *db = m_statManager.sqliteDb();

    // SQLite itself ends the transaction by the second table's insert
    ASSERT_TRUE(db->execute("CREATE TRIGGER fail_day BEFORE INSERT ON traffic_app_day"
                            "  BEGIN SELECT RAISE(ROLLBACK, 'test'); END;"));

    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_FALSE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_app_month;"), 0);
    ASSERT_EQ(dbValue("SELECT count(*) FROM traffic_hour;"), 0);

    // The bytes are written once
    ASSERT_TRUE(db->execute("DROP TRIGGER fail_day;"));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app_hour;"), 100);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 100);
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_hour;"), 100);
}

TEST_F(StatTrafficTest, flushAfterFailedCommit)
{
    SqliteDb *db = m_statManager.sqliteDb();

    // A writing statement in progress fails the commit of the traffic's clearing
    SqliteStmt stmt;
    ASSERT_TRUE(stmt.prepare(db,
            "INSERT INTO app(path, creat_time) VALUES('1', 1), ('2', 1) RETURNING app_id;"));
    ASSERT_EQ(stmt.step(), SqliteStmt::StepRow);

    // Its error is returned
    ASSERT_FALSE(m_statManager.clearTraffic());
    stmt.reset();

    ASSERT_TRUE(db->isAutoCommit());
    ASSERT_EQ(dbValue("SELECT count(*) FROM app;"), 1);

    ASSERT_TRUE(logTraf(100, startTime));
    ASSERT_TRUE(m_statManager.flushTraffic());
    ASSERT_EQ(dbValue("SELECT in_bytes FROM traffic_app;"), 100);
}
