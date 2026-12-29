#pragma once

#include <QSignalSpy>

#include <googletest.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <common/fortconf.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <rpc/confappmanagerrpc.h>
#include <util/conf/confutil.h>
#include <util/ioc/ioccontainer.h>

class ConfAppManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

namespace {

struct ConfAppTestEnv
{
    IocContainer ioc;
    ConfManager confManager { ":memory:" };
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;
    NiceMock<MockDriverManager> driverManager;

    ConfAppTestEnv()
    {
        ioc.pinToThread();
        ioc.set<ConfManager>(confManager);
        ioc.set<ConfAppManager>(confAppManager);
        ioc.set<ConfProxyManager>(confProxyManager);
        ioc.set<DriverManager>(driverManager);

        confManager.setUp();
    }

    qint64 addApp(const char *path, quint32 groups = 0)
    {
        App app;
        app.appOriginPath = app.appPath = path;
        app.groups = groups;
        return confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    }

    int countApps(const char *cond)
    {
        return DbQuery(confManager.sqliteDb())
                .sql(QString("SELECT count(*) FROM app WHERE %1;").arg(cond))
                .execute()
                .toInt();
    }
};

}

void ConfAppManagerTest::SetUp() { }

void ConfAppManagerTest::TearDown() { }

TEST_F(ConfAppManagerTest, addAlertedApp)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;
    NiceMock<MockDriverManager> driverManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfAppManager>(confAppManager);
    ioc.set<ConfProxyManager>(confProxyManager);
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

TEST_F(ConfAppManagerTest, updateAppsGroup)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    const qint64 appId1 = env.addApp("c:\\test\\app1.exe");
    const qint64 appId2 = env.addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    // Enable group 1 on both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsGroup({ appId1, appId2 }, 1, true));
    ASSERT_EQ(env.confAppManager.appById(appId1).groups, 1u << 0);
    ASSERT_EQ(env.confAppManager.appById(appId2).groups, 1u << 0);
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Enable group 2 on app1 only
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(1).WillOnce(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsGroup({ appId1 }, 2, true));
    ASSERT_EQ(env.confAppManager.appById(appId1).groups, (1u << 0) | (1u << 1));
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // No change: driver is not updated
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_TRUE(env.confAppManager.updateAppsGroup({ appId1, appId2 }, 1, true));
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Disable group 1 on both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsGroup({ appId1, appId2 }, 1, false));
    ASSERT_EQ(env.confAppManager.appById(appId1).groups, 1u << 1);
    ASSERT_EQ(env.confAppManager.appById(appId2).groups, 0u);
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Invalid group ids
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_FALSE(env.confAppManager.updateAppsGroup({ appId1 }, 0, true));
    ASSERT_FALSE(
            env.confAppManager.updateAppsGroup({ appId1 }, ConfUtil::groupMaxCount() + 1, true));
}

TEST_F(ConfAppManagerTest, addAppsRule)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    const qint64 appId1 = env.addApp("c:\\test\\app1.exe");
    const qint64 appId2 = env.addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    // Add rules 10, 20, 30
    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 10));
    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 20));
    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 30));
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 10, 20, 30 }));

    // Delete 10 and 20, leaving 30 with order_index = 3; adding 5 must append it after 30
    ASSERT_TRUE(DbQuery(env.confManager.sqliteDb())
                    .sql("DELETE FROM app_rule WHERE app_id = ?1 AND rule_id IN (10, 20);")
                    .vars({ appId1 })
                    .executeOk());
    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 5));
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 30, 5 }));

    // Duplicate rule: no driver update
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 5));
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 30, 5 }));
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Fill app1 to the maximum rule count
    const int maxRules = ConfUtil::ruleSetMaxCount();
    for (quint16 ruleId = 100; env.confAppManager.appById(appId1).ruleSet.size() < maxRules;
            ++ruleId) {
        ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, ruleId));
    }

    // Adding to { app2, app1 } fails and rolls back app2
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_FALSE(env.confAppManager.addAppsRule({ appId2, appId1 }, 999));
    ASSERT_TRUE(env.confAppManager.appById(appId2).ruleSet.isEmpty());
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet.size(), maxRules);
    Mock::VerifyAndClearExpectations(&env.driverManager);
}

TEST_F(ConfAppManagerTest, rollbackOnRuleSetError)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    const qint64 appId1 = env.addApp("c:\\test\\app1.exe");
    const qint64 appId2 = env.addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    ASSERT_TRUE(env.confAppManager.addAppsRule({ appId1 }, 10));

    // The rule 20 isn't inserted for app1
    ASSERT_TRUE(env.confManager.sqliteDb()->executeStr(
            QString("CREATE TRIGGER app_rule_insert BEFORE INSERT ON app_rule"
                    "  WHEN NEW.app_id = %1 AND NEW.rule_id = 20"
                    "  BEGIN SELECT RAISE(ABORT, 'test'); END;")
                    .arg(appId1)));

    EXPECT_CALL(env.driverManager, writeApp).Times(0);

    ASSERT_FALSE(env.confAppManager.addAppsRule({ appId2, appId1 }, 20));
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 10 }));
    ASSERT_TRUE(env.confAppManager.appById(appId2).ruleSet.isEmpty());

    App app = env.confAppManager.appById(appId1);
    app.notes = "edited";
    app.ruleSet = { 10, 20 };
    ASSERT_FALSE(env.confAppManager.updateApp(app));
    ASSERT_TRUE(env.confAppManager.appById(appId1).notes.isEmpty());
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 10 }));

    // The old rules aren't deleted
    ASSERT_TRUE(env.confManager.sqliteDb()->executeStr(
            "CREATE TRIGGER app_rule_delete BEFORE DELETE ON app_rule"
            "  BEGIN SELECT RAISE(ABORT, 'test'); END;"));

    ASSERT_FALSE(env.confAppManager.addAppsRule({ appId1 }, 30));
    ASSERT_EQ(env.confAppManager.appById(appId1).ruleSet, (RuleSetList { 10 }));
}

TEST_F(ConfAppManagerTest, updateAppsProxy)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    const qint64 appId1 = env.addApp("c:\\test\\app1.exe");
    const qint64 appId2 = env.addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    // Assign proxy 2 to both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsProxy({ appId1, appId2 }, 2));
    ASSERT_EQ(env.confAppManager.appById(appId1).proxyId, 2);
    ASSERT_EQ(env.confAppManager.appById(appId2).proxyId, 2);
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // No change: driver is not updated
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_TRUE(env.confAppManager.updateAppsProxy({ appId1, appId2 }, 2));
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Assign default proxy to app1 only
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(1).WillOnce(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsProxy({ appId1 }, App::ProxyIdDefault));
    ASSERT_EQ(env.confAppManager.appById(appId1).proxyId, App::ProxyIdDefault);
    ASSERT_EQ(env.confAppManager.appById(appId2).proxyId, 2);
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Clear proxy on both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsProxy({ appId1, appId2 }, 0));
    ASSERT_EQ(env.confAppManager.appById(appId1).proxyId, 0);
    ASSERT_EQ(env.confAppManager.appById(appId2).proxyId, 0);
    ASSERT_EQ(env.countApps("proxy_id IS NULL"), 2);
}

TEST_F(ConfAppManagerTest, updateAppsBind)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    const qint64 appId1 = env.addApp("c:\\test\\app1.exe");
    const qint64 appId2 = env.addApp("c:\\test\\app2.exe");
    ASSERT_NE(appId1, 0);
    ASSERT_NE(appId2, 0);

    // Assign interface 2 to both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsBind({ appId1, appId2 }, 2));
    ASSERT_EQ(env.confAppManager.appById(appId1).bindId, 2);
    ASSERT_EQ(env.confAppManager.appById(appId2).bindId, 2);
    ASSERT_EQ(env.confAppManager.appById(appId1).proxyId, 0);
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // No change: driver is not updated
    EXPECT_CALL(env.driverManager, writeApp).Times(0);
    ASSERT_TRUE(env.confAppManager.updateAppsBind({ appId1, appId2 }, 2));
    Mock::VerifyAndClearExpectations(&env.driverManager);

    // Clear interface on both apps
    EXPECT_CALL(env.driverManager, writeApp(_, false)).Times(2).WillRepeatedly(Return(true));
    ASSERT_TRUE(env.confAppManager.updateAppsBind({ appId1, appId2 }, 0));
    ASSERT_EQ(env.confAppManager.appById(appId1).bindId, 0);
    ASSERT_EQ(env.confAppManager.appById(appId2).bindId, 0);
    ASSERT_EQ(env.countApps("bind_id IS NULL"), 2);
}

TEST_F(ConfAppManagerTest, appFieldsSaved)
{
    ConfAppTestEnv env;
    ON_CALL(env.driverManager, writeApp).WillByDefault(Return(true));

    // The neighboring fields differ
    App app;
    app.appOriginPath = app.appPath = "c:\\test\\app1.exe";
    app.appName = "App1";
    app.notes = "Notes";
    app.killChild = true;
    app.blockOutbound = true;
    app.blockLan = true;
    app.logAllowedConn = false;
    app.ask = true;
    app.groups = 0b101u;
    app.inLimitEnabled = false;
    app.speedLimits = { .in_limit_id = 1, .out_limit_id = 2 };
    app.proxyId = 3;
    app.bindId = 4;
    app.zones.accept_mask = 0b01u;
    app.zones.reject_mask = 0b10u;
    app.filtersText = "tcp(443)";
    app.scheduleAction = App::ActionAllow;
    app.scheduleTime = QDateTime::currentDateTime().addDays(1);

    ASSERT_TRUE(ConfAppManagerRpc::varListToApp(ConfAppManagerRpc::appToVarList(app))
                    .isOptionsEqual(app));

    // Inserted
    ASSERT_TRUE(env.confAppManager.addOrUpdateApp(app));
    app.scheduleTime = env.confAppManager.appById(app.appId).scheduleTime; // stored in seconds
    ASSERT_TRUE(app.scheduleTime.isValid());
    ASSERT_TRUE(env.confAppManager.appById(app.appId).isOptionsEqual(app));

    // Updated
    app.blockInet = true;
    app.blockLan = false;
    app.parked = true;
    ASSERT_TRUE(env.confAppManager.updateApp(app));
    ASSERT_TRUE(env.confAppManager.appById(app.appId).isOptionsEqual(app));
}
