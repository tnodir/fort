#pragma once

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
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
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

class FileChangeFieldTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    static AppInfo signedInfo(
            const QString &version, const QByteArray &hash, const QString &signer = "CN=Test");
    static App exactApp(const AppFileSnapshot &snapshot);
    static App maskApp(const AppFileSnapshot &snapshot = {});

    // Adds the mask knowing the file by the path
    App addMaskApp(const QString &filePath, const AppFileSnapshot &file);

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

AppInfo FileChangeFieldTest::signedInfo(
        const QString &version, const QByteArray &hash, const QString &signer)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = signer;
    appInfo.signerRoot = QByteArray(20, 'r');
    appInfo.productVersion = version;
    appInfo.fileHash = hash;

    return appInfo;
}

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

App FileChangeFieldTest::addMaskApp(const QString &filePath, const AppFileSnapshot &file)
{
    App app = maskApp();
    EXPECT_TRUE(m_confAppManager.addOrUpdateApp(app));

    app.fileSnapshot = file;
    EXPECT_TRUE(m_confAppManager.updateAppFileSnapshot(app, FileUtil::normalizePath(filePath)));

    app.fileSnapshot = {};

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

    const auto line = field.findChild<QLineEdit *>("lineChange");
    ASSERT_NE(line, nullptr);

    const auto cbAccept = field.findChild<QCheckBox *>("cbAccept");
    ASSERT_NE(cbAccept, nullptr);

    const auto iconAlert = field.findChild<QLabel *>("iconAlert");
    ASSERT_NE(iconAlert, nullptr);

    field.setAppInfo(maskApp(snapshot), appInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(line->text(), "a.exe: 1.0, other content");
    ASSERT_TRUE(line->toolTip().startsWith(filePath + "\n1.0, other content\n\n"));
    ASSERT_FALSE(cbAccept->isHidden());
    ASSERT_FALSE(iconAlert->isHidden());

    // Not read
    appInfo.signStatus = AppInfo::SignError;

    field.setAppInfo(maskApp(snapshot), appInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(line->text(), "a.exe: can't be verified");
    ASSERT_EQ(line->toolTip(), filePath + "\ncan't be verified");
    ASSERT_TRUE(cbAccept->isHidden());
    ASSERT_FALSE(iconAlert->isHidden());

    // Not checked yet
    field.setAppInfo(maskApp(snapshot), {}, filePath);
    ASSERT_TRUE(field.isHidden());

    // Deleted or inaccessible
    AppInfo missingInfo;
    missingInfo.fileExists = false;

    field.setAppInfo(maskApp(snapshot), missingInfo, filePath);
    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(line->text(), "a.exe: not found or not accessible");
    ASSERT_TRUE(cbAccept->isHidden());
    ASSERT_FALSE(iconAlert->isHidden());
    ASSERT_EQ(field.fileSnapshot(snapshot).hash, snapshot.hash);

    // An exact path's one isn't told
    field.setAppInfo(exactApp(snapshot), missingInfo);
    ASSERT_TRUE(field.isHidden());
}

// The mask's file is shown in its actual case, but known by the normalized path
TEST_F(FileChangeFieldTest, maskRealFilePath)
{
    const QString filePath = "C:\\mask\\a.exe";
    const QString realFilePath = "C:\\Mask\\A.exe";

    const App app = addMaskApp(filePath, signedInfo("2.0", "b").fileSnapshot());
    const AppInfo appInfo = signedInfo("1.0", "a");

    FileChangeField field;
    field.initialize(/*accept=*/false);

    const auto line = field.findChild<QLineEdit *>("lineChange");

    field.setAppInfo(app, appInfo, realFilePath);
    ASSERT_EQ(line->text(), "A.exe: 1.0, older version");
    ASSERT_TRUE(line->toolTip().startsWith(realFilePath + '\n'));
}

// A long file's name doesn't widen the field: the line is clipped, its tooltip has the whole text
TEST_F(FileChangeFieldTest, maskLongFileName)
{
    const QString dirPath = "C:\\mask\\";
    const QString longFileName = QString(200, 'a') + ".exe";

    const AppFileSnapshot snapshot = { .version = "1.0", .hash = "a" };

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.productVersion = "1.0";
    appInfo.fileHash = "b";

    FileChangeField field;
    field.initialize(/*accept=*/true);

    const auto line = field.findChild<QLineEdit *>("lineChange");

    field.setAppInfo(maskApp(snapshot), appInfo, dirPath + "a.exe");
    const int width = field.sizeHint().width();

    field.setAppInfo(maskApp(snapshot), appInfo, dirPath + longFileName);
    ASSERT_EQ(line->text(), longFileName + ": 1.0, other content");
    ASSERT_EQ(line->cursorPosition(), 0);
    ASSERT_TRUE(line->toolTip().startsWith(dirPath + longFileName + "\n1.0, other content\n\n"));
    ASSERT_EQ(field.sizeHint().width(), width);
}

// The mask's file without a snapshot, older than its known one
TEST_F(FileChangeFieldTest, maskOlderFile)
{
    const QString filePath = "C:\\mask\\1.0\\a.exe";

    const App app = addMaskApp("C:\\mask\\2.0\\a.exe", signedInfo("2.0", "b").fileSnapshot());
    const AppInfo appInfo = signedInfo("1.0", "a");

    for (const bool accept : { false, true }) {
        FileChangeField field;
        field.initialize(accept);

        const auto line = field.findChild<QLineEdit *>("lineChange");
        const auto cbAccept = field.findChild<QCheckBox *>("cbAccept");

        field.setAppInfo(app, appInfo, filePath);
        ASSERT_EQ(line->text(), "a.exe: 1.0, older version");
        ASSERT_FALSE(cbAccept->isHidden());
        ASSERT_EQ(field.fileSnapshot({}).hash, accept ? appInfo.fileHash : QByteArray());
    }

    // Not checked: neither told nor taken
    const auto checkNotTaken = [&](const App &uncheckedApp) {
        FileChangeField field;
        field.initialize(/*accept=*/true);

        field.setAppInfo(uncheckedApp, appInfo, filePath);
        ASSERT_TRUE(field.isHidden());
        ASSERT_TRUE(field.fileSnapshot({}).isEmpty());
    };

    App uncheckedApp = app;
    uncheckedApp.checkFileChanges = false;
    checkNotTaken(uncheckedApp);

    m_settings.iniOpt().setFileChangeAskMode(IniOptions::FileChangeAskNever);
    checkNotTaken(app);
}

// The mask's file isn't of the mask's publisher
TEST_F(FileChangeFieldTest, maskAnotherPublisher)
{
    const QString filePath = "C:\\mask\\a.exe";

    AppInfo appInfo = signedInfo("1.0", "a");

    Publisher publisher = appInfo.signPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    App app = maskApp();
    app.publisherId = publisher.publisherId;

    FileChangeField field;
    field.initialize(/*accept=*/true);

    const auto line = field.findChild<QLineEdit *>("lineChange");
    const auto cbAccept = field.findChild<QCheckBox *>("cbAccept");
    const auto iconAlert = field.findChild<QLabel *>("iconAlert");

    field.setAppInfo(app, appInfo, filePath);
    ASSERT_TRUE(field.isHidden());

    const auto checkText = [&](const QString &text) {
        field.setAppInfo(app, appInfo, filePath);
        ASSERT_FALSE(field.isHidden());
        ASSERT_EQ(line->text(), text);
        ASSERT_TRUE(cbAccept->isHidden());
        ASSERT_FALSE(iconAlert->isHidden());
        ASSERT_TRUE(field.fileSnapshot({}).isEmpty());
    };

    appInfo.signer = "CN=Other";
    checkText("a.exe: another publisher");

    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.signer.clear();
    checkText("a.exe: not signed");

    appInfo.signStatus = AppInfo::SignError;
    checkText("a.exe: can't be verified");
}

// The mask's file updated by the Service since its alert
TEST_F(FileChangeFieldTest, maskUpdatedFile)
{
    const AppInfo appInfo = signedInfo("2.0", "b");

    const AppFileSnapshot snapshot =
            signedInfo("1.0", "a").fileSnapshot().updatedBy(appInfo.fileSnapshot());

    FileChangeField field;
    field.initialize(/*accept=*/false);

    const auto line = field.findChild<QLineEdit *>("lineChange");
    const auto cbAccept = field.findChild<QCheckBox *>("cbAccept");
    const auto iconAlert = field.findChild<QLabel *>("iconAlert");

    field.setAppInfo(maskApp(snapshot), appInfo, "C:\\mask\\a.exe");
    ASSERT_FALSE(field.isHidden());
    ASSERT_TRUE(line->text().startsWith("a.exe: Updated: 1.0 → 2.0, "));
    ASSERT_TRUE(cbAccept->isHidden());
    ASSERT_TRUE(iconAlert->isHidden());
}

// The change is told by the versions and its reason
TEST_F(FileChangeFieldTest, changeText)
{
    const AppFileSnapshot snapshot = {
        .signStatus = AppInfo::SignValid,
        .version = "1.0",
        .signer = "CN=Test",
        .hash = "a",
    };

    struct
    {
        QString version;
        QString signer;
        QString text;
    } const tests[] = {
        { "0.9", "CN=Test", "1.0 → 0.9" },
        { "2.0", "", "1.0 → 2.0, not signed" },
        { "2.0", "CN=Other", "1.0 → 2.0, publisher changed" },
        { "1.0", "CN=Test", "1.0, other content" },
        { "1.0", "", "1.0, not signed" },
        { "", "", "1.0 → ?, not signed" },
    };

    m_settings.iniOpt().setFileChangeAskMode(IniOptions::FileChangeAskAny);

    FileChangeField field;
    field.initialize(/*accept=*/false);

    const auto line = field.findChild<QLineEdit *>("lineChange");
    ASSERT_NE(line, nullptr);

    for (const auto &test : tests) {
        AppInfo appInfo;
        appInfo.signStatus = test.signer.isEmpty() ? AppInfo::SignUnsigned : AppInfo::SignValid;
        appInfo.signer = test.signer;
        appInfo.productVersion = test.version;
        appInfo.fileHash = "b";

        field.setAppInfo(exactApp(snapshot), appInfo);
        ASSERT_FALSE(field.isHidden());
        ASSERT_EQ(line->text(), test.text);
        ASSERT_EQ(line->toolTip(), test.text);
    }

    // Not changed
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.productVersion = "1.0";
    appInfo.fileHash = "a";

    field.setAppInfo(exactApp(snapshot), appInfo);
    ASSERT_TRUE(field.isHidden());
}
