#pragma once

#include <QLabel>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/conftimeperiodmanager.h>
#include <form/prog/pages/general/filechangefield.h>
#include <manager/envmanager.h>
#include <util/ioc/ioccontainer.h>

class FileChangeFieldTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    static App exactApp(const AppFileSnapshot &snapshot);
    static App maskApp(const AppFileSnapshot &snapshot = {});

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
};

void FileChangeFieldTest::SetUp()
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

    m_confManager.setUp();
}

void FileChangeFieldTest::TearDown() { }

App FileChangeFieldTest::exactApp(const AppFileSnapshot &snapshot)
{
    App app;
    app.fileSnapshot = snapshot;

    return app;
}

App FileChangeFieldTest::maskApp(const AppFileSnapshot &snapshot)
{
    App app;
    app.isWildcard = true;
    app.appOriginPath = app.appPath = "C:\\mask\\**";
    app.fileSnapshot = snapshot;

    return app;
}

// The file is taken as the snapshot only when its signer is known
TEST_F(FileChangeFieldTest, fileSnapshot)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Other";
    appInfo.fileHash = "b";

    AppInfo errorInfo = appInfo;
    errorInfo.signStatus = AppInfo::SignError;
    errorInfo.signer.clear();

    const AppFileSnapshot snapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    FileChangeField field;
    field.initialize(/*accept=*/true);

    // The first snapshot
    field.setAppInfo(App(), errorInfo);
    ASSERT_TRUE(field.fileSnapshot({}).isEmpty());

    field.setAppInfo(App(), appInfo);
    ASSERT_EQ(field.fileSnapshot({}).hash, appInfo.fileHash);

    // The accepted change
    field.setAppInfo(exactApp(snapshot), errorInfo);
    ASSERT_EQ(field.fileSnapshot(snapshot).hash, snapshot.hash);
    ASSERT_TRUE(field.isHidden());

    field.setAppInfo(exactApp(snapshot), appInfo);
    ASSERT_EQ(field.fileSnapshot(snapshot).hash, appInfo.fileHash);
}

// The snapshot updated by the Service, while the field is shown, isn't replaced by the former one
TEST_F(FileChangeFieldTest, updatedFileSnapshot)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.fileHash = "a";

    const AppFileSnapshot snapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };
    const AppFileSnapshot updatedSnapshot = { .version = "2.0", .signer = "CN=Test", .hash = "b" };

    for (const bool accept : { false, true }) {
        FileChangeField field;
        field.initialize(accept);

        field.setAppInfo(exactApp(snapshot), appInfo);
        ASSERT_EQ(field.fileSnapshot(updatedSnapshot).hash, updatedSnapshot.hash);

        // The first one is taken by the Service
        field.setAppInfo(App(), appInfo);
        ASSERT_EQ(field.fileSnapshot(snapshot).hash, snapshot.hash);
    }

    // The change isn't accepted
    appInfo.signer = "CN=Other";
    appInfo.fileHash = "c";

    FileChangeField field;
    field.initialize(/*accept=*/false);

    field.setAppInfo(exactApp(snapshot), appInfo);
    ASSERT_EQ(field.fileSnapshot(updatedSnapshot).hash, updatedSnapshot.hash);
}

// The mask's alerted file is told by its name
TEST_F(FileChangeFieldTest, maskFile)
{
    const QString filePath = "C:\\mask\\a.exe";

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.productVersion = "1.0";
    appInfo.fileHash = "b";

    const AppFileSnapshot snapshot = { .version = "1.0", .hash = "a" };

    FileChangeField field;
    field.initialize(/*accept=*/true);

    const auto label = field.findChild<QLabel *>("labelChange");
    ASSERT_NE(label, nullptr);

    field.setAppInfo(maskApp(snapshot), appInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(label->text(), "a.exe: File changed");
    ASSERT_TRUE(label->toolTip().startsWith(filePath + "\n\n"));

    // Not read
    appInfo.signStatus = AppInfo::SignError;

    field.setAppInfo(maskApp(snapshot), appInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(label->text(), "a.exe: The file can't be verified");

    // Not checked yet
    field.setAppInfo(maskApp(snapshot), {}, filePath);
    ASSERT_TRUE(field.isHidden());

    // Deleted or inaccessible
    AppInfo missingInfo;
    missingInfo.fileExists = false;

    field.setAppInfo(maskApp(snapshot), missingInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(label->text(), "a.exe: not found or not accessible");

    // An exact path's one isn't told
    field.setAppInfo(exactApp(snapshot), missingInfo);
    ASSERT_TRUE(field.isHidden());
}
