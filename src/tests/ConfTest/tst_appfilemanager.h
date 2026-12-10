#pragma once

#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockappinfomanager.h>
#include <mocks/mockdrivermanager.h>

#include <appinfo/appfilemanager.h>
#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/publisher.h>
#include <driver/drivercommon.h>
#include <driver/drivermanager.h>
#include <log/logentryprocsign.h>
#include <manager/envmanager.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

namespace {

inline constexpr char appPath[] = "C:\\test\\app.exe";

inline constexpr char testRoot[] = "0123456789ABCDEF0123456789ABCDEF01234567";

}

class AppFileManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    Publisher addTestPublisher();
    qint64 addApp(const QString &path, quint16 publisherId);
    bool isAppAlerted(qint64 appId);

    QString logProcSign(quint32 pid, const QString &path, qint64 appId, bool writable = false);
    void checkProcFile(
            quint32 pid, const AppInfo &appInfo, qint64 appId, const QString &path = appPath);

    static AppInfo readInfo();

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfBindManager m_confBindManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    EnvManager m_envManager;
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
    m_ioc.set<ConfBindManager>(m_confBindManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<EnvManager>(m_envManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);

    m_confManager.setUp();
    m_appFileManager.setUp();

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));
}

void AppFileManagerTest::TearDown()
{
    m_appFileManager.tearDown();
}

Publisher AppFileManagerTest::addTestPublisher()
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    publisher.roots = { testRoot };

    m_confPublisherManager.addPublisher(publisher);

    return publisher;
}

qint64 AppFileManagerTest::addApp(const QString &path, quint16 publisherId)
{
    App app;
    app.appOriginPath = app.appPath = path;
    app.isWildcard = ConfUtil::hasWildcard(path);
    app.publisherId = publisherId;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

bool AppFileManagerTest::isAppAlerted(qint64 appId)
{
    return m_confAppManager.appById(appId).alerted;
}

QString AppFileManagerTest::logProcSign(
        quint32 pid, const QString &path, qint64 appId, bool writable)
{
    LogEntryProcSign entry(pid, path);
    entry.setAppId(appId);
    entry.setWritable(writable);

    m_appFileManager.logProcSign(entry);

    return entry.path();
}

void AppFileManagerTest::checkProcFile(
        quint32 pid, const AppInfo &appInfo, qint64 appId, const QString &path)
{
    const QString procPath = logProcSign(pid, path, appId);

    AppInfo fileInfo = appInfo;
    fileInfo.fileKey.fileId = 1; // the file is read

    emit m_appInfoManager.lookupInfoUrgentFinished(procPath, fileInfo);
}

AppInfo AppFileManagerTest::readInfo()
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.fileHash = "a";
    appInfo.fileKey = { .volumeSerial = 1, .fileId = 2 };

    return appInfo;
}

// A Program with a publisher, without a snapshot
TEST_F(AppFileManagerTest, alertPublisherMismatch)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const qint64 appId = addApp(appPath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = publisher.signer;
    appInfo.signerRoot = QByteArray::fromHex(testRoot);

    // The publisher's file
    EXPECT_CALL(m_driverManager, writeApp).Times(0);

    checkProcFile(1, appInfo, appId);
    ASSERT_FALSE(isAppAlerted(appId));

    Mock::VerifyAndClearExpectations(&m_driverManager);

    // Another publisher's file
    EXPECT_CALL(m_driverManager, writeApp(_, false)).WillOnce(Return(true));

    appInfo.signer = "CN=Other, O=Other Inc, C=US";

    checkProcFile(2, appInfo, appId);
    ASSERT_TRUE(isAppAlerted(appId));
}

// The text's path lines of a Program with a publisher, found by the driver; its masks are the
// publisher's masks, not found by the path
TEST_F(AppFileManagerTest, alertTextPublisherMismatch)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const qint64 appId = addApp("C:\\test\\app.exe\nC:\\mask\\**", publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = publisher.signer;
    appInfo.signerRoot = QByteArray::fromHex(testRoot);

    // The publisher's file
    checkProcFile(1, appInfo, appId, "C:\\test\\app.exe");
    ASSERT_FALSE(isAppAlerted(appId));

    // Another publisher's file
    appInfo.signer = "CN=Other, O=Other Inc, C=US";

    checkProcFile(2, appInfo, /*appId=*/0, "C:\\mask\\app.exe");
    ASSERT_FALSE(isAppAlerted(appId));

    checkProcFile(3, appInfo, appId, "C:\\test\\app.exe");
    ASSERT_TRUE(isAppAlerted(appId));
}

// The process's file open for writing
TEST_F(AppFileManagerTest, alertUnverifiedFile)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    const qint64 noChecksAppId = addApp("C:\\test\\nochecks.exe", /*publisherId=*/0);
    ASSERT_NE(appId, 0);
    ASSERT_NE(noChecksAppId, 0);

    EXPECT_CALL(m_driverManager, writeApp(_, false)).WillOnce(Return(true));

    logProcSign(1, appPath, appId, /*writable=*/true);
    ASSERT_TRUE(isAppAlerted(appId));

    // The Program doesn't check its file
    logProcSign(2, "C:\\test\\nochecks.exe", noChecksAppId, /*writable=*/true);
    ASSERT_FALSE(isAppAlerted(noChecksAppId));
}

// The answer to the driver: unverified, for the Program the driver found
TEST_F(AppFileManagerTest, answerUnverifiedFile)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    ASSERT_NE(appId, 0);

    QByteArray buf;
    EXPECT_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .WillOnce(DoAll(SaveArg<0>(&buf), Return(true)));

    logProcSign(1, appPath, appId, /*writable=*/true);

    QTest::qWait(50);
    ASSERT_EQ(buf.size(), sizeof(FORT_PROC_PUBLISHER));

    const auto proc = reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
    ASSERT_TRUE(proc->app_file.unverified);
    ASSERT_FALSE(proc->app_file.changed);
    ASSERT_EQ(proc->app_file.publisher_id, 0);
    ASSERT_EQ(proc->process_id, 1);
    ASSERT_EQ(proc->app_id, appId);
}

// The answer not taken by the driver is sent again
TEST_F(AppFileManagerTest, resendAnswer)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    ASSERT_NE(appId, 0);

    QByteArray buf;
    EXPECT_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .WillOnce(Return(false))
            .WillOnce(DoAll(SaveArg<0>(&buf), Return(true)));

    logProcSign(1, appPath, appId, /*writable=*/true);

    ASSERT_TRUE(QTest::qWaitFor([&] { return !buf.isEmpty(); }, 3000));
    ASSERT_EQ(buf.size(), sizeof(FORT_PROC_PUBLISHER));

    const auto proc = reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
    ASSERT_EQ(proc->process_id, 1);
    ASSERT_TRUE(proc->app_file.unverified);

    // The taken one isn't
    QTest::qWait(1200);
}

// The path's file replaced after the process's start, without USN (FAT): by the file IDs
TEST_F(AppFileManagerTest, answerReplacedFileWithoutUsn)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    ASSERT_NE(appId, 0);

    QByteArray buf;
    EXPECT_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .Times(2)
            .WillRepeatedly(DoAll(SaveArg<0>(&buf), Return(true)));

    // The path's current file
    const AppInfo appInfo = readInfo();

    const auto procAnswer = [&](quint32 pid, quint64 fileId) {
        LogEntryProcSign entry(pid, appPath);
        entry.setAppId(appId);
        entry.setVolumeSerial(1);
        entry.setFileId(fileId);

        m_appFileManager.logProcSign(entry);

        // Another file is looked up again
        emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), appInfo);
        emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), appInfo);

        QTest::qWait(50);

        if (buf.size() != sizeof(FORT_PROC_PUBLISHER)) {
            return FORT_PROC_PUBLISHER {};
        }

        return *reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
    };

    // Another file
    const FORT_PROC_PUBLISHER replaced = procAnswer(1, 3);
    ASSERT_EQ(replaced.process_id, 1);
    ASSERT_TRUE(replaced.app_file.unverified);

    // The process's file
    const FORT_PROC_PUBLISHER same = procAnswer(2, 2);
    ASSERT_EQ(same.process_id, 2);
    ASSERT_FALSE(same.app_file.unverified);
}

// The path's file info not read or read before the process's file: looked up again
TEST_F(AppFileManagerTest, answerStaleFileInfo)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const qint64 appId = addApp(appPath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    QByteArray buf;
    EXPECT_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .WillRepeatedly(DoAll(SaveArg<0>(&buf), Return(true)));

    AppInfo signedInfo;
    signedInfo.signStatus = AppInfo::SignValid;
    signedInfo.signer = publisher.signer;
    signedInfo.signerRoot = QByteArray::fromHex(testRoot);
    signedInfo.fileKey = { .volumeSerial = 1, .usn = 20, .fileId = 2 };

    const auto procAnswer = [&](quint32 pid, const AppInfo &info, const AppInfo &infoAgain) {
        LogEntryProcSign entry(pid, appPath);
        entry.setAppId(appId);
        entry.setVolumeSerial(1);
        entry.setFileId(2);
        entry.setUsn(10);

        m_appFileManager.logProcSign(entry);

        emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), info);
        emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), infoAgain);

        if (!QTest::qWaitFor([&] { return !buf.isEmpty(); }, 1000)
                || buf.size() != sizeof(FORT_PROC_PUBLISHER)) {
            return FORT_PROC_PUBLISHER {};
        }

        const FORT_PROC_PUBLISHER proc = *reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
        buf.clear();

        return proc;
    };

    // Not read (the file is locked)
    const FORT_PROC_PUBLISHER unread = procAnswer(1, AppInfo(), AppInfo());
    ASSERT_EQ(unread.process_id, 1);
    ASSERT_TRUE(unread.app_file.unverified);

    // Read before the process's file was written: the next lookup is of the process's file
    AppInfo staleInfo;
    staleInfo.fileKey = { .volumeSerial = 1, .usn = 5, .fileId = 2 };

    const FORT_PROC_PUBLISHER fresh = procAnswer(2, staleInfo, signedInfo);
    ASSERT_EQ(fresh.process_id, 2);
    ASSERT_FALSE(fresh.app_file.unverified);
    ASSERT_EQ(fresh.app_file.publisher_id, publisher.publisherId);
}

// The inherited name's snapshot isn't the process's file: its change isn't alerted
TEST_F(AppFileManagerTest, inheritedAppSnapshot)
{
    App app;
    app.appOriginPath = app.appPath = appPath;
    app.fileSnapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Other";
    appInfo.fileHash = "b";

    // The child process of another file
    LogEntryProcSign entry(1, "C:\\test\\child.exe");
    entry.setInherited(true);
    entry.setAppId(app.appId);

    m_appFileManager.logProcSign(entry);

    emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), appInfo);
    ASSERT_FALSE(isAppAlerted(app.appId));

    // The Program's changed file
    checkProcFile(2, appInfo, app.appId);
    ASSERT_TRUE(isAppAlerted(app.appId));
}

// The Program's updates without the file's acceptance keep its alert
TEST_F(AppFileManagerTest, alertTillFileAccepted)
{
    const QString filePath = m_tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    const QString path = FileUtil::toNativeSeparators(filePath);

    AppInfo oldInfo;
    oldInfo.signStatus = AppInfo::SignValid;
    oldInfo.signer = "CN=Test";
    oldInfo.fileHash = "a";

    // The path's current file
    AppInfo newInfo = oldInfo;
    newInfo.signer = "CN=Other";
    newInfo.fileHash = "b";

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault(DoAll(SetArgReferee<1>(newInfo), Return(true)));

    const auto addSnapshotApp = [&](const QString &appPath) {
        App app;
        app.appOriginPath = app.appPath = appPath;
        app.fileSnapshot = oldInfo.fileSnapshot();

        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 appId = addSnapshotApp(path);
    const qint64 lastAppId = addSnapshotApp("C:\\test\\last.exe");
    ASSERT_NE(appId, 0);
    ASSERT_NE(lastAppId, 0);

    checkProcFile(1, newInfo, appId, path);
    checkProcFile(2, newInfo, lastAppId, path);
    ASSERT_TRUE(isAppAlerted(appId));
    ASSERT_TRUE(isAppAlerted(lastAppId));

    const auto alertedAgain = [&](qint64 id) {
        return QTest::qWaitFor([&] { return isAppAlerted(id); }, 1000);
    };

    // The last Program alerted again proves the recheck of all the processes
    const auto rechecked = [&] {
        return m_confAppManager.updateAppsBlocked({ lastAppId }, App::ActionAllow)
                && !isAppAlerted(lastAppId) && alertedAgain(lastAppId);
    };

    // Allowed in the Programs list
    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appId }, App::ActionAllow));
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_TRUE(alertedAgain(appId));

    ASSERT_TRUE(m_confAppManager.updateAppsTimer({ appId }, /*minutes=*/10));
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_TRUE(alertedAgain(appId));

    // Edited without the file's acceptance
    App app = m_confAppManager.appById(appId);
    app.notes = "test";
    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_TRUE(alertedAgain(appId));

    // The alerts cleared by the user
    ASSERT_TRUE(m_confAppManager.clearAlerts());
    ASSERT_TRUE(rechecked());
    ASSERT_FALSE(isAppAlerted(appId));

    // Blocked by the user
    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appId }, App::ActionBlock));
    ASSERT_TRUE(rechecked());
    ASSERT_FALSE(isAppAlerted(appId));

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appId }, App::ActionAllow));
    ASSERT_TRUE(alertedAgain(appId));

    // The file's change accepted
    app = m_confAppManager.appById(appId);
    app.fileSnapshot = newInfo.fileSnapshot();
    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_TRUE(rechecked());
    ASSERT_FALSE(isAppAlerted(appId));

    // The former file's process: the path's file is accepted already
    checkProcFile(3, oldInfo, appId, path);
    ASSERT_TRUE(isAppAlerted(appId));

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appId }, App::ActionAllow));
    ASSERT_TRUE(rechecked());
    ASSERT_FALSE(isAppAlerted(appId));
}

// The file's check timed out: the driver's connections stop waiting, the later answer alerts
TEST_F(AppFileManagerTest, alertAfterCheckTimeout)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/1);
    ASSERT_NE(appId, 0);

    m_appFileManager.setCheckTimeout(100);

    // The lookup doesn't end
    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent(_));
    EXPECT_CALL(m_driverManager, writePending).WillOnce(Return(true));

    const QString path = logProcSign(1, appPath, appId);

    QTest::qWait(300);
    ASSERT_FALSE(isAppAlerted(appId));

    Mock::VerifyAndClearExpectations(&m_driverManager);

    // An unsigned file
    emit m_appInfoManager.lookupInfoUrgentFinished(path, readInfo());
    ASSERT_TRUE(isAppAlerted(appId));
}

// A publisher only by its roots: another root's certificate of its signer isn't its
TEST_F(AppFileManagerTest, publisherRoots)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const auto filePublisherId = [&](const QString &signer, const char *rootHex) {
        AppInfo appInfo;
        appInfo.signStatus = AppInfo::SignValid;
        appInfo.signer = signer;
        appInfo.signerRoot = QByteArray::fromHex(rootHex);

        return m_appFileManager.fileAnswer(appInfo.fileSnapshot(), appPath, App()).publisher_id;
    };

    constexpr char root2011[] = "8F43288AD272F3103B6FB1428485EA3014C0BCFE";

    ASSERT_EQ(filePublisherId(publisher.signer, testRoot), publisher.publisherId);
    ASSERT_EQ(filePublisherId(publisher.signer, root2011), 0);
    ASSERT_EQ(filePublisherId(publisher.signer, ""), 0);

    // An existing signer's publisher takes the new roots
    Publisher sameSigner = publisher;
    sameSigner.publisherId = 0;
    sameSigner.roots = { root2011 };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(sameSigner));
    ASSERT_EQ(sameSigner.publisherId, publisher.publisherId);
    ASSERT_EQ(sameSigner.roots, QStringList({ testRoot, root2011 }));
    ASSERT_EQ(filePublisherId(publisher.signer, root2011), publisher.publisherId);
    ASSERT_EQ(filePublisherId(publisher.signer, testRoot), publisher.publisherId);

    ASSERT_EQ(filePublisherId("CN=Unknown", testRoot), 0);
}

// A publisher added later rechecks the processes answered without it
TEST_F(AppFileManagerTest, recheckByPublishers)
{
    QByteArray buf;
    EXPECT_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .WillRepeatedly(DoAll(SaveArg<0>(&buf), Return(true)));

    const auto answerPublisherId = [&]() -> int {
        if (!QTest::qWaitFor([&] { return !buf.isEmpty(); }, 1000))
            return -1;

        if (buf.size() != sizeof(FORT_PROC_PUBLISHER))
            return -1;

        const auto proc = reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
        buf.clear();

        return proc->app_file.publisher_id;
    };

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test, O=Test Inc, C=US";
    appInfo.signerRoot = QByteArray::fromHex(testRoot);

    checkProcFile(1, appInfo, /*appId=*/0);
    ASSERT_EQ(answerPublisherId(), 0);

    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());
    ASSERT_EQ(answerPublisherId(), publisher.publisherId);
}

// After a failed signature's check the file is unverified, when its signer decides
TEST_F(AppFileManagerTest, answerSignError)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    AppInfo appInfo = readInfo();
    appInfo.signStatus = AppInfo::SignError;

    const AppFileSnapshot file = appInfo.fileSnapshot();

    const auto isUnverified = [&](const App &app) {
        const FORT_APP_FILE answer = m_appFileManager.fileAnswer(file, appPath, app);
        EXPECT_FALSE(answer.changed && answer.unverified);
        return bool(answer.unverified);
    };

    // The unknown program's file may be of a trusted publisher
    ASSERT_TRUE(isUnverified(App()));

    App app;
    app.appId = 1;
    app.appOriginPath = app.appPath = appPath;
    ASSERT_FALSE(isUnverified(app));

    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(isUnverified(app));

    // The snapshot's file, then a changed one: it may be the publisher's update
    app.publisherId = 0;
    app.fileSnapshot = { .version = "1.0", .signer = publisher.signer, .hash = file.hash };
    ASSERT_FALSE(isUnverified(app));

    app.fileSnapshot.hash = "old";
    ASSERT_TRUE(isUnverified(app));
}
