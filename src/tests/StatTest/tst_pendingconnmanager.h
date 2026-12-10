#pragma once

#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>

#include <appinfo/appfilemanager.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/conftimeperiodmanager.h>
#include <driver/drivercommon.h>
#include <log/logentryconn.h>
#include <manager/envmanager.h>
#include <stat/pendingconnmanager.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

namespace {

inline constexpr char appPath[] = "C:\\test\\app.exe";

}

class PendingConnManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    App addApp(const QString &path, quint16 publisherId = 0);
    quint16 addPublisher();

    void logConn(const App &app, quint64 flowId, bool appAsked);
    bool waitConnsCount(int count);

    // The flows reauthorized by the program's update
    QVector<quint64> updateApp(App &app, App::Action action);

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    EnvManager m_envManager;
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfBindManager m_confBindManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    NiceMock<MockDriverManager> m_driverManager;
    AppFileManager m_appFileManager;
    PendingConnManager m_pendingConnManager { m_tempDir.filePath("pending.db") };

    QVector<quint64> m_reauthFlows;
};

void PendingConnManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<EnvManager>(m_envManager);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfBindManager>(m_confBindManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<AppFileManager>(m_appFileManager);
    m_ioc.set<PendingConnManager>(m_pendingConnManager);

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));
    ON_CALL(m_driverManager, writePending(_, DriverCommon::ioctlReauthPending()))
            .WillByDefault([&](QByteArray &buf, quint32 /*code*/) {
                const auto flowIds = reinterpret_cast<const quint64 *>(buf.constData());

                m_reauthFlows.append(
                        QVector<quint64>(flowIds, flowIds + buf.size() / sizeof(quint64)));
                return true;
            });

    m_confManager.setUp();
    m_pendingConnManager.setUp();
}

void PendingConnManagerTest::TearDown()
{
    m_pendingConnManager.tearDown();
}

App PendingConnManagerTest::addApp(const QString &path, quint16 publisherId)
{
    App app;
    app.isWildcard = ConfUtil::hasWildcard(path);
    app.publisherId = publisherId;
    app.appOriginPath = path;
    app.appPath = FileUtil::normalizePath(path);
    app.setAction(App::ActionAsk);

    m_confAppManager.addOrUpdateApp(app);

    return app;
}

quint16 PendingConnManagerTest::addPublisher()
{
    Publisher publisher;
    publisher.signer = "CN=Test";
    publisher.roots = { Publisher::rootText(QByteArray(20, 'r')) };

    m_confPublisherManager.addPublisher(publisher);

    return publisher.publisherId;
}

void PendingConnManagerTest::logConn(const App &app, quint64 flowId, bool appAsked)
{
    LogEntryConn entry;
    entry.setAppId(app.appId);
    entry.setKernelPath(appPath);
    entry.setConnTime(DateUtil::getUnixTime());
    entry.setFlowId(flowId);
    entry.setBlocked(true);
    entry.setAppAsked(appAsked);

    m_pendingConnManager.logConn(entry);
}

bool PendingConnManagerTest::waitConnsCount(int count)
{
    return QTest::qWaitFor(
            [&] {
                return DbQuery(m_pendingConnManager.roSqliteDb())
                               .sql("SELECT COUNT(*) FROM conn;")
                               .execute()
                               .toInt()
                        == count;
            },
            3000);
}

QVector<quint64> PendingConnManagerTest::updateApp(App &app, App::Action action)
{
    m_reauthFlows.clear();

    app.setAction(action);

    m_confAppManager.updateApp(app);

    return m_reauthFlows;
}

TEST_F(PendingConnManagerTest, updatedApp)
{
    App app = addApp(appPath);
    ASSERT_NE(app.appId, 0);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    logConn(app, /*flowId=*/2, /*appAsked=*/false);
    ASSERT_TRUE(waitConnsCount(2));

    // The one asked by a Rule waits for the user or the program's Block
    ASSERT_EQ(updateApp(app, App::ActionAllow), QVector<quint64>({ 1 }));
    ASSERT_TRUE(waitConnsCount(1));

    logConn(app, /*flowId=*/3, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(2));

    ASSERT_EQ(updateApp(app, App::ActionBlock), QVector<quint64>({ 2, 3 }));
    ASSERT_TRUE(waitConnsCount(0));
}

// The driver decides the ones asked by the data of a program checking its files
TEST_F(PendingConnManagerTest, fileCheckedApp)
{
    App app = addApp("C:\\test\\**", addPublisher());
    ASSERT_NE(app.appId, 0);
    ASSERT_NE(app.publisherId, 0);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    logConn(app, /*flowId=*/2, /*appAsked=*/false);
    ASSERT_TRUE(waitConnsCount(2));

    ASSERT_TRUE(updateApp(app, App::ActionAllow).isEmpty());
    ASSERT_TRUE(waitConnsCount(2));

    ASSERT_EQ(updateApp(app, App::ActionBlock), QVector<quint64>({ 2 }));
    ASSERT_TRUE(waitConnsCount(1));
}
