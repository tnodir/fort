#pragma once

#include <QSignalSpy>

#include <googletest.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>

#include <common/fortconf.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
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
