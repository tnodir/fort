#pragma once

#include <QSignalSpy>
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
#include <form/prog/putoffalerts.h>
#include <log/logentryconn.h>
#include <manager/envmanager.h>
#include <stat/pendingconnmanager.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

namespace {

inline constexpr char appPath[] = "C:\\test\\app.exe";
inline constexpr char otherAppPath[] = "C:\\test\\other.exe";
}

class PendingConnManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    App addApp(const QString &path, quint16 publisherId = 0);
    quint16 addPublisher();

    void logConn(const App &app, quint64 flowId, bool appAsked,
            qint64 connTime = DateUtil::getUnixTime());
    bool waitConnsCount(int count);

    qint64 putOffEndTime() const;

    // The paused connection's program to be shown
    qint64 pendingAppId(bool withPutOff = false) const;

    // The program is alerted anew after the user's answer
    bool alertAppAgain(App &app);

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
    PutOffAlerts m_putOffAlerts;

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
    m_putOffAlerts.setUp();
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

void PendingConnManagerTest::logConn(const App &app, quint64 flowId, bool appAsked, qint64 connTime)
{
    LogEntryConn entry;
    entry.setAppId(app.appId);
    entry.setKernelPath(app.isWildcard ? QString(appPath) : app.appPath);
    entry.setConnTime(connTime);
    entry.setFlowId(flowId);
    entry.setBlocked(true);
    entry.setAppAsked(appAsked);

    m_pendingConnManager.logConn(entry);
}

qint64 PendingConnManagerTest::putOffEndTime() const
{
    return DateUtil::getUnixTime() + m_confManager.conf().askToConnectSeconds();
}

qint64 PendingConnManagerTest::pendingAppId(bool withPutOff) const
{
    return m_putOffAlerts.oldestConnApp({}, withPutOff).confAppId;
}

bool PendingConnManagerTest::alertAppAgain(App &app)
{
    QSignalSpy spy(&m_confAppManager, &ConfAppManager::appUpdated);

    updateApp(app, App::ActionAsk);

    return spy.wait() && m_confAppManager.addAlertedApp(app.appId);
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

TEST_F(PendingConnManagerTest, putOffApp)
{
    const App app = addApp(appPath);
    const App otherApp = addApp(otherAppPath);

    const qint64 now = DateUtil::getUnixTime();

    logConn(app, /*flowId=*/1, /*appAsked=*/true, now);
    logConn(otherApp, /*flowId=*/2, /*appAsked=*/true, now);
    ASSERT_TRUE(waitConnsCount(2));

    ASSERT_EQ(pendingAppId(), app.appId);
    ASSERT_EQ(m_putOffAlerts.oldestConnApp(app.connApp()).confAppId, otherApp.appId);

    m_putOffAlerts.putOffApp(app);
    ASSERT_EQ(pendingAppId(), otherApp.appId);

    m_putOffAlerts.putOffApp(otherApp);
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());

    // By the user
    ASSERT_EQ(pendingAppId(/*withPutOff=*/true), app.appId);

    // In the pause and after it: the end time's second may have passed since
    logConn(app, /*flowId=*/3, /*appAsked=*/true, now + m_confManager.conf().askToConnectSeconds());
    ASSERT_TRUE(waitConnsCount(3));
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());

    logConn(otherApp, /*flowId=*/4, /*appAsked=*/true, putOffEndTime() + 1);
    ASSERT_TRUE(waitConnsCount(4));
    ASSERT_EQ(pendingAppId(), otherApp.appId);

    m_putOffAlerts.clear();
    ASSERT_EQ(pendingAppId(), app.appId);
}

TEST_F(PendingConnManagerTest, putOffWildcard)
{
    const App app = addApp("C:\\test\\**");
    ASSERT_TRUE(app.isWildcard);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));
    ASSERT_EQ(pendingAppId(), app.appId);

    m_putOffAlerts.putOffApp(app);
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());
}

TEST_F(PendingConnManagerTest, putOffAlertedApp)
{
    App app = addApp(appPath);
    const App otherApp = addApp(otherAppPath);

    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), app.appId);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));

    m_putOffAlerts.putOffApp(app);
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);
    ASSERT_EQ(m_putOffAlerts.alertAppId(/*withPutOff=*/true), app.appId);
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());

    ASSERT_TRUE(m_confAppManager.addAlertedApp(otherApp.appId));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), otherApp.appId);
    m_putOffAlerts.putOffApp(otherApp);
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);

    // The new alert is shown in the pause too
    ASSERT_TRUE(alertAppAgain(app));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), app.appId);
    ASSERT_EQ(pendingAppId(), app.appId);
}

// The mask's alert is put off with its file: another file's one is shown in the pause too
TEST_F(PendingConnManagerTest, putOffAlertFile)
{
    const QString aPath = "C:\\test\\a.exe";
    const QString bPath = "C:\\test\\b.exe";

    const App app = addApp("C:\\test\\**");
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, aPath));

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));

    m_putOffAlerts.putOffApp(m_confAppManager.appById(app.appId));

    // The put off file stays the alert's one
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, bPath));
    ASSERT_FALSE(m_putOffAlerts.hasAlertApp());

    QSignalSpy spy(&m_confAppManager, &ConfAppManager::appUpdated);

    ASSERT_TRUE(m_confAppManager.resetAlertedAppFile(app.appId, aPath));
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, bPath));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), app.appId);
    ASSERT_EQ(pendingAppId(), app.appId);

    // The replaced file's alert is a new one, when it's back
    ASSERT_TRUE(spy.wait());
    ASSERT_TRUE(m_confAppManager.resetAlertedAppFile(app.appId, bPath));
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, aPath));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), app.appId);

    m_putOffAlerts.putOffApp(m_confAppManager.appById(app.appId));
    ASSERT_FALSE(m_putOffAlerts.hasAlertApp());
}

// The alert's file is replaced, while the window shows the previous one
TEST_F(PendingConnManagerTest, putOffShownAlertFile)
{
    const QString aPath = "C:\\test\\a.exe";

    const quint32 appId = addApp("C:\\test\\**").appId;
    ASSERT_TRUE(m_confAppManager.addAlertedApp(appId, aPath));

    const App shownApp = m_confAppManager.appById(appId);

    ASSERT_TRUE(m_confAppManager.resetAlertedAppFile(appId, aPath));
    ASSERT_TRUE(m_confAppManager.addAlertedApp(appId, "C:\\test\\b.exe"));

    m_putOffAlerts.putOffApp(shownApp);
    ASSERT_EQ(m_putOffAlerts.alertAppId(), appId);

    m_putOffAlerts.putOffAlert(shownApp);
    ASSERT_EQ(m_putOffAlerts.alertAppId(), appId);

    m_putOffAlerts.putOffAlert(m_confAppManager.appById(appId));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);
}

// The put off alert is accepted elsewhere and another file is alerted at once, before the update
TEST_F(PendingConnManagerTest, putOffAcceptedAlertFile)
{
    App app = addApp("C:\\test\\**");
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, "C:\\test\\a.exe"));

    m_putOffAlerts.putOffApp(m_confAppManager.appById(app.appId));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);

    updateApp(app, App::ActionAllow);
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId, "C:\\test\\b.exe"));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), app.appId);
}

// The program's paused connections are decided: its next one isn't put off
TEST_F(PendingConnManagerTest, putOffAlert)
{
    const App app = addApp(appPath);

    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId));

    // Its pause is ended
    m_putOffAlerts.putOffApp(app);
    m_putOffAlerts.putOffAlert(app);
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);

    // The alerted one is kept without the pause, when another one is added
    m_putOffAlerts.putOffAlert(addApp(otherAppPath));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));
    ASSERT_EQ(pendingAppId(), app.appId);
}

// The saved program's next paused connection is shown in the pause too
TEST_F(PendingConnManagerTest, putOffAnsweredApp)
{
    App app = addApp(appPath);

    m_putOffAlerts.putOffApp(app);
    updateApp(app, App::ActionAsk);

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());

    m_putOffAlerts.removeApp(app.connApp());
    ASSERT_EQ(pendingAppId(), app.appId);
}

// The alerted program is answered by its saving elsewhere: it's shown in the pause too
TEST_F(PendingConnManagerTest, putOffAnsweredAlert)
{
    App app = addApp(appPath);
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId));

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));

    m_putOffAlerts.putOffApp(app);
    ASSERT_FALSE(m_putOffAlerts.hasAlertApp());
    ASSERT_TRUE(m_putOffAlerts.hasAlertApp(/*withPutOff=*/true));

    updateApp(app, App::ActionAsk);
    ASSERT_TRUE(QTest::qWaitFor([&] { return pendingAppId() == app.appId; }));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), 0);
}

// The deleted program's paused connections aren't shown, till it's alerted as a new one
TEST_F(PendingConnManagerTest, putOffDeletedApp)
{
    const App app = addApp(appPath);
    ASSERT_TRUE(m_confAppManager.addAlertedApp(app.appId));

    logConn(app, /*flowId=*/1, /*appAsked=*/true);
    ASSERT_TRUE(waitConnsCount(1));
    ASSERT_EQ(pendingAppId(), app.appId);

    ASSERT_TRUE(m_confAppManager.deleteApps({ app.appId }));
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());
    ASSERT_EQ(pendingAppId(/*withPutOff=*/true), app.appId);

    const App newApp = addApp(appPath);
    ASSERT_NE(newApp.appId, app.appId);
    ASSERT_TRUE(m_putOffAlerts.oldestConnApp().isNull());

    ASSERT_TRUE(m_confAppManager.addAlertedApp(newApp.appId));
    ASSERT_EQ(m_putOffAlerts.alertAppId(), newApp.appId);
    ASSERT_EQ(m_putOffAlerts.oldestConnApp().appPath, app.appPath);
}

// Only the Rule's alert is marked: the asked program may be alerted itself
TEST_F(PendingConnManagerTest, alertedConn)
{
    LogEntryConn entry;
    entry.setKernelPath(appPath);
    entry.setConnTime(DateUtil::getUnixTime());
    entry.setAppAlerted(true);

    entry.setAlerted(false);
    m_pendingConnManager.logConn(entry);

    entry.setAlerted(true);
    m_pendingConnManager.logConn(entry);

    ASSERT_TRUE(waitConnsCount(2));

    const auto alertedCount = DbQuery(m_pendingConnManager.roSqliteDb())
                                      .sql("SELECT SUM(alerted) FROM conn;")
                                      .execute()
                                      .toInt();
    ASSERT_EQ(alertedCount, 1);
}
