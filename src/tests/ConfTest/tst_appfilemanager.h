#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <mocks/mockappinfomanager.h>
#include <mocks/mockdrivermanager.h>

#include <appinfo/appfilemanager.h>
#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/publisher.h>
#include <driver/drivermanager.h>
#include <fortsettings.h>
#include <log/logentryprocsign.h>
#include <util/ioc/ioccontainer.h>

namespace {

class AppFileIniSettings : public FortSettings
{
public:
    explicit AppFileIniSettings(const QString &filePath) { setupIni(filePath); }
};

inline constexpr char appPath[] = "C:\\test\\app.exe";

}

class AppFileManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    qint64 addApp(const QString &path, quint16 publisherId);
    bool isAppAlerted(qint64 appId);

    QString logProcSign(quint32 pid, const QString &path, bool writable = false);
    void checkProcFile(quint32 pid, const AppInfo &appInfo);

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    AppFileIniSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    NiceMock<MockDriverManager> m_driverManager;
    NiceMock<MockAppInfoManager> m_appInfoManager;
    AppFileManager m_appFileManager;
};

void AppFileManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);

    m_confManager.setUp();
    m_appFileManager.setUp();

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));
}

void AppFileManagerTest::TearDown()
{
    m_appFileManager.tearDown();
}

qint64 AppFileManagerTest::addApp(const QString &path, quint16 publisherId)
{
    App app;
    app.appOriginPath = app.appPath = path;
    app.publisherId = publisherId;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

bool AppFileManagerTest::isAppAlerted(qint64 appId)
{
    return m_confAppManager.appById(appId).alerted;
}

QString AppFileManagerTest::logProcSign(quint32 pid, const QString &path, bool writable)
{
    LogEntryProcSign entry(pid, path);
    entry.setWritable(writable);

    m_appFileManager.logProcSign(entry);

    return entry.path();
}

void AppFileManagerTest::checkProcFile(quint32 pid, const AppInfo &appInfo)
{
    const QString path = logProcSign(pid, appPath);

    emit m_appInfoManager.lookupInfoFinished(path, appInfo);
}

// A Program with a publisher, without a snapshot
TEST_F(AppFileManagerTest, alertPublisherMismatch)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";

    ASSERT_TRUE(m_confAppManager.addPublisher(publisher));

    const qint64 appId = addApp(appPath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = publisher.signer;

    // The publisher's file
    EXPECT_CALL(m_driverManager, writeApp).Times(0);

    checkProcFile(1, appInfo);
    ASSERT_FALSE(isAppAlerted(appId));

    Mock::VerifyAndClearExpectations(&m_driverManager);

    // Another publisher's file
    EXPECT_CALL(m_driverManager, writeApp(_, false)).WillOnce(Return(true));

    appInfo.signer = "CN=Other, O=Other Inc, C=US";

    checkProcFile(2, appInfo);
    ASSERT_TRUE(isAppAlerted(appId));
}

// The first snapshot of a Program with a publisher
TEST_F(AppFileManagerTest, firstSnapshotPublisher)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";

    ASSERT_TRUE(m_confAppManager.addPublisher(publisher));

    const qint64 appId = addApp(appPath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Other, O=Other Inc, C=US";
    appInfo.fileHash = "hash";

    // Another publisher's file
    checkProcFile(1, appInfo);
    ASSERT_TRUE(m_confAppManager.appById(appId).fileSnapshot.isEmpty());

    // The publisher's file
    appInfo.signer = publisher.signer;

    checkProcFile(2, appInfo);
    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.signer, publisher.signer);
}

// The process's file open for writing
TEST_F(AppFileManagerTest, alertUnverifiedFile)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    const qint64 noChecksAppId = addApp("C:\\test\\nochecks.exe", /*publisherId=*/0);
    ASSERT_NE(appId, 0);
    ASSERT_NE(noChecksAppId, 0);

    EXPECT_CALL(m_driverManager, writeApp(_, false)).WillOnce(Return(true));

    logProcSign(1, appPath, /*writable=*/true);
    ASSERT_TRUE(isAppAlerted(appId));

    // The Program doesn't check its file
    logProcSign(2, "C:\\test\\nochecks.exe", /*writable=*/true);
    ASSERT_FALSE(isAppAlerted(noChecksAppId));
}

// The file's check timed out
TEST_F(AppFileManagerTest, alertCheckTimeout)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    ASSERT_NE(appId, 0);

    QSignalSpy spy(&m_confAppManager, &ConfAppManager::appAlerted);

    logProcSign(1, appPath);
    ASSERT_FALSE(isAppAlerted(appId));

    ASSERT_TRUE(spy.wait(10000));
    ASSERT_TRUE(isAppAlerted(appId));
}
