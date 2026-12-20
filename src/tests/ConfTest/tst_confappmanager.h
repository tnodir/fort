#pragma once

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <common/fortconf.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confmigration.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/conftimeperiodmanager.h>
#include <driver/drivermanager.h>
#include <manager/envmanager.h>
#include <rpc/confappmanagerrpc.h>
#include <util/ioc/ioccontainer.h>

class ConfAppManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void ConfAppManagerTest::SetUp() { }

void ConfAppManagerTest::TearDown() { }

TEST_F(ConfAppManagerTest, addAlertedApp)
{
    IocContainer ioc;
    ioc.pinToThread();

    QTemporaryDir tempDir;
    IniFileSettings settings(tempDir.filePath("test.ini"));
    ConfManager confManager(":memory:");
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;
    ConfPublisherManager confPublisherManager;
    NiceMock<MockDriverManager> driverManager;

    ioc.set<FortSettings>(settings);
    ioc.set<ConfManager>(confManager);
    ioc.set<ConfAppManager>(confAppManager);
    ioc.set<ConfProxyManager>(confProxyManager);
    ioc.set<ConfPublisherManager>(confPublisherManager);
    ioc.set<DriverManager>(driverManager);

    confManager.setUp();

    ON_CALL(driverManager, writeApp).WillByDefault(Return(true));

    const auto addApp = [&](const char *path) {
        App app;
        app.appOriginPath = app.appPath = path;
        return confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 appId1 = addApp("c:\\test\\app1.exe");
    const qint64 appId2 = addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    const auto alertsCount = [&] {
        return DbQuery(confManager.sqliteDb()).sql("SELECT COUNT(*) FROM app_alert;").execute();
    };

    QSignalSpy spy(&confAppManager, &ConfAppManager::appAlerted);

    // The driver's Program is alerted
    QByteArray appBuf;
    EXPECT_CALL(driverManager, writeApp(_, false))
            .WillOnce(DoAll(SaveArg<0>(&appBuf), Return(true)));

    ASSERT_TRUE(confAppManager.addAlertedApp(appId1));
    ASSERT_EQ(alertsCount(), 1);
    ASSERT_TRUE(confAppManager.appById(appId1).alerted);

    ASSERT_GE(appBuf.size(), int(sizeof(FORT_APP_ENTRY)));
    ASSERT_TRUE(PCFORT_APP_ENTRY(appBuf.constData())->app_data.flags.alerted);

    ASSERT_TRUE(spy.wait());
    ASSERT_EQ(spy.count(), 1);

    Mock::VerifyAndClearExpectations(&driverManager);

    // The alerted app's next connection: not written again. The signal is delayed by a timer, so
    // its absence has no event to be checked after.
    EXPECT_CALL(driverManager, writeApp).Times(0);

    ASSERT_TRUE(confAppManager.addAlertedApp(appId1));
    ASSERT_EQ(alertsCount(), 1);

    Mock::VerifyAndClearExpectations(&driverManager);

    EXPECT_CALL(driverManager, writeApp(_, false)).WillOnce(Return(true));

    ASSERT_TRUE(confAppManager.addAlertedApp(appId2));
    ASSERT_EQ(alertsCount(), 2);

    Mock::VerifyAndClearExpectations(&driverManager);

    // The deleted app's connection
    const qint64 appId3 = addApp("c:\\test\\app3.exe");
    ASSERT_NE(appId3, 0);
    ASSERT_TRUE(confAppManager.deleteApps({ appId3 }));

    EXPECT_CALL(driverManager, writeApp).Times(0);

    ASSERT_TRUE(confAppManager.addAlertedApp(appId3));
    ASSERT_EQ(alertsCount(), 2);
}

TEST_F(ConfAppManagerTest, saveAppFileCheck)
{
    IocContainer ioc;
    ioc.pinToThread();

    QTemporaryDir tempDir;
    IniFileSettings settings(tempDir.filePath("test.ini"));
    ConfManager confManager(":memory:");
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;
    ConfPublisherManager confPublisherManager;
    DriverManager driverManager(nullptr, /*useDevice=*/false);

    ioc.set<FortSettings>(settings);
    ioc.set<ConfManager>(confManager);
    ioc.set<ConfAppManager>(confAppManager);
    ioc.set<ConfProxyManager>(confProxyManager);
    ioc.set<ConfPublisherManager>(confPublisherManager);
    ioc.set<DriverManager>(driverManager);

    confManager.setUp();

    App app;
    app.appOriginPath = app.appPath = "c:\\test\\app.exe";
    app.filtersText = "tcp(80)";
    app.publisherId = 7;
    app.fileSnapshot = {
        .signStatus = 1,
        .updateTime = QDateTime::fromMSecsSinceEpoch(1700000000000),
        .version = "1.2.3",
        .prevVersion = "1.2.2",
        .signer = "CN=Test, O=Test Inc, C=US",
        .signerRoot = "0123456789ABCDEF0123456789ABCDEF01234567",
        .subject = "CN=Test, O=Test Inc, L=City, C=US",
        .hash = QByteArray(32, 'h'),
    };
    app.ruleSet = { 3 };
    app.scheduleAction = App::ActionAllow;

    const auto checkSavedApp = [&] {
        const App savedApp = confAppManager.appById(app.appId);

        ASSERT_TRUE(savedApp.isFileEqual(app));
        ASSERT_EQ(savedApp.filtersText, app.filtersText);
        ASSERT_EQ(savedApp.ruleSet, app.ruleSet);
        ASSERT_EQ(savedApp.scheduleAction, app.scheduleAction);
    };

    ASSERT_TRUE(confAppManager.addOrUpdateApp(app));
    ASSERT_TRUE(app.isValid());
    ASSERT_FALSE(app.fileSnapshot.acceptTime.isNull()); // accepted on the save
    checkSavedApp();

    // By the RPC
    const App rpcApp = ConfAppManagerRpc::varListToApp(ConfAppManagerRpc::appToVarList(app));
    ASSERT_TRUE(rpcApp.isOptionsEqual(app));

    app.publisherId = 0;
    app.checkFileChanges = false;
    app.fileSnapshot = {};
    app.scheduleAction = App::ActionBlock;

    ASSERT_TRUE(confAppManager.updateApp(app));
    checkSavedApp();

    const auto count = [&](const char *sql) {
        return DbQuery(confManager.sqliteDb()).sql(sql).execute().toInt();
    };

    ASSERT_EQ(count("SELECT COUNT(*) FROM app WHERE publisher_id IS NULL;"), 1);
    ASSERT_EQ(count("SELECT COUNT(*) FROM app_file;"), 0);
}

namespace {

// The backup's publishers: B = 1, A = 2, trusted: B
void createAppsBackup(const QString &filePath)
{
    SqliteDb backupDb(filePath);
    auto opt = ConfMigration::migrateOptions();
    ASSERT_TRUE(backupDb.openAndMigrate(opt));

    ASSERT_TRUE(DbQuery(&backupDb)
                    .sql("INSERT INTO publisher(publisher_id, signer, name, roots)"
                         "  VALUES(1, 'B', 'b', '0B'), (2, 'A', 'a', '0A');")
                    .executeOk());
    ASSERT_TRUE(DbQuery(&backupDb)
                    .sql("INSERT INTO app(app_id, path, name, blocked, publisher_id,"
                         "    creat_time)"
                         "  VALUES(1, 'b.exe', 'b', 0, 1, 0),"
                         "    (2, 'a.exe', 'a', 0, 2, 0),"
                         "    (3, 'none.exe', 'none', 0, NULL, 0);")
                    .executeOk());
    ASSERT_TRUE(DbQuery(&backupDb)
                    .sql("INSERT INTO app_file(app_id, path, file_hash, accept_time)"
                         "  VALUES(1, 'b.exe', x'0B', 1), (2, 'a.exe', x'0A', 1);")
                    .executeOk());
    ASSERT_TRUE(DbQuery(&backupDb)
                    .sql("INSERT INTO trusted_publisher(publisher_id, enabled)"
                         "  VALUES(1, 1), (2, 0);")
                    .executeOk());
}

// The publishers: A = 1, trusted; the Programs: a.exe = 1
void addExistingApps(SqliteDb *sqliteDb)
{
    ASSERT_TRUE(DbQuery(sqliteDb)
                    .sql("INSERT INTO publisher(signer, name, roots) VALUES('A', 'a', '0A');")
                    .executeOk());
    ASSERT_TRUE(DbQuery(sqliteDb)
                    .sql("INSERT INTO trusted_publisher(publisher_id, enabled) VALUES(1, 1);")
                    .executeOk());
    ASSERT_TRUE(DbQuery(sqliteDb)
                    .sql("INSERT INTO app(path, name, blocked, creat_time)"
                         "  VALUES('a.exe', 'a', 0, 0);")
                    .executeOk());
}

}

TEST_F(ConfAppManagerTest, importAppsBackupPublishers)
{
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString dbFileName = "conf.db";
    const QString backupDir = tempDir.filePath("backup");
    ASSERT_TRUE(QDir().mkpath(backupDir));

    ASSERT_NO_FATAL_FAILURE(createAppsBackup(backupDir + '/' + dbFileName));

    IocContainer ioc;
    ioc.pinToThread();

    IniFileSettings settings(tempDir.filePath("test.ini"));
    ConfManager confManager(tempDir.filePath(dbFileName));
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;
    ConfPublisherManager confPublisherManager;
    ConfTimePeriodManager confTimePeriodManager;
    EnvManager envManager;
    NiceMock<MockDriverManager> driverManager;

    ioc.set<FortSettings>(settings);
    ioc.set<ConfManager>(confManager);
    ioc.set<ConfAppManager>(confAppManager);
    ioc.set<ConfProxyManager>(confProxyManager);
    ioc.set<ConfPublisherManager>(confPublisherManager);
    ioc.set<ConfTimePeriodManager>(confTimePeriodManager);
    ioc.set<DriverManager>(driverManager);
    ioc.set<EnvManager>(envManager);

    confManager.setUp();

    ASSERT_NO_FATAL_FAILURE(addExistingApps(confManager.sqliteDb()));

    ASSERT_TRUE(confAppManager.importAppsBackup(backupDir));

    const auto appPublisher = [&](const char *path) {
        return DbQuery(confManager.sqliteDb())
                .sql("SELECT ifnull(p.signer, '') || ':' || hex(ifnull(f.file_hash, ''))"
                     "  FROM app t LEFT JOIN publisher p ON p.publisher_id = t.publisher_id"
                     "    LEFT JOIN app_file f ON f.app_id = t.app_id AND f.path = t.path"
                     "  WHERE t.path = ?1;")
                .vars({ path })
                .execute()
                .toString();
    };

    // The existing Program is kept as is
    ASSERT_EQ(appPublisher("b.exe"), QString("B:0B"));
    ASSERT_EQ(appPublisher("a.exe"), QString(":"));
    ASSERT_EQ(appPublisher("none.exe"), QString(":"));

    const auto publisherId = [&](const char *signer) {
        return DbQuery(confManager.sqliteDb())
                .sql("SELECT publisher_id FROM publisher WHERE signer = ?1;")
                .vars({ signer })
                .execute()
                .toInt();
    };

    ASSERT_EQ(publisherId("A"), 1);
    ASSERT_EQ(publisherId("B"), 2);

    // The existing trust is kept as is
    const QString trustedPublishers =
            DbQuery(confManager.sqliteDb())
                    .sql("SELECT group_concat(item, ',') FROM"
                         "  (SELECT p.signer || ':' || t.enabled AS item"
                         "    FROM trusted_publisher t JOIN publisher p USING(publisher_id)"
                         "    ORDER BY p.signer);")
                    .execute()
                    .toString();

    ASSERT_EQ(trustedPublishers, QString("A:1,B:1"));
}
