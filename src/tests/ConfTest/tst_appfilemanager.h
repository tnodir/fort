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
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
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

}

class AppFileManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    qint64 addApp(const QString &path, quint16 publisherId);
    bool isAppAlerted(qint64 appId);
    QByteArray appFileHash(qint64 appId, const QString &path);

    QString logProcSign(quint32 pid, const QString &path, qint64 appId, bool writable = false);
    void checkProcFile(
            quint32 pid, const AppInfo &appInfo, qint64 appId, const QString &path = appPath);

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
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
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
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

QByteArray AppFileManagerTest::appFileHash(qint64 appId, const QString &path)
{
    return m_confAppManager.appFileSnapshot(appId, FileUtil::normalizePath(path)).hash;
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

    emit m_appInfoManager.lookupInfoUrgentFinished(procPath, appInfo);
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
// publisher's Programs, not found by the path
TEST_F(AppFileManagerTest, alertTextPublisherMismatch)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";

    ASSERT_TRUE(m_confAppManager.addPublisher(publisher));

    const qint64 appId = addApp("C:\\test\\app.exe\nC:\\mask\\**", publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = publisher.signer;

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
    checkProcFile(1, appInfo, appId);
    ASSERT_TRUE(m_confAppManager.appById(appId).fileSnapshot.isEmpty());

    // The publisher's file
    appInfo.signer = publisher.signer;

    checkProcFile(2, appInfo, appId);
    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.signer, publisher.signer);
}

// A mask's files' first snapshots, taken by their processes' checks; a changed file is alerted
TEST_F(AppFileManagerTest, maskFileSnapshots)
{
    const QString aPath = "C:\\mask\\a.exe";
    const QString bPath = "C:\\mask\\b.exe";

    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.fileHash = "a";

    checkProcFile(1, appInfo, appId, aPath);
    ASSERT_EQ(appFileHash(appId, aPath), QByteArray("a"));
    ASSERT_FALSE(isAppAlerted(appId));

    // The mask's another file
    appInfo.fileHash = "b";

    checkProcFile(2, appInfo, appId, bPath);
    ASSERT_EQ(appFileHash(appId, bPath), QByteArray("b"));
    ASSERT_EQ(appFileHash(appId, aPath), QByteArray("a"));
    ASSERT_FALSE(isAppAlerted(appId));

    // Another publisher's file
    appInfo.signer = "CN=Other";

    checkProcFile(3, appInfo, appId, aPath);
    ASSERT_EQ(appFileHash(appId, aPath), QByteArray("a"));
    ASSERT_TRUE(isAppAlerted(appId));

    // All the changes accepted: the next checked files are taken
    ASSERT_TRUE(m_confAppManager.acceptAppFileChanges(appId));
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_TRUE(appFileHash(appId, aPath).isEmpty());
    ASSERT_TRUE(appFileHash(appId, bPath).isEmpty());

    checkProcFile(4, appInfo, appId, aPath);
    ASSERT_EQ(appFileHash(appId, aPath), QByteArray("b"));
    ASSERT_FALSE(isAppAlerted(appId));
}

// A mask's files' snapshots are deleted with the files no longer listed, with the Program
TEST_F(AppFileManagerTest, maskFileSnapshotsDeleted)
{
    const QString aPath = "C:\\mask\\a.exe";
    const QString bPath = "C:\\other\\b.exe";

    const qint64 appId = addApp("C:\\mask\\**\nC:\\other\\*.exe", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.fileHash = "a";

    checkProcFile(1, appInfo, appId, aPath);
    checkProcFile(2, appInfo, appId, bPath);
    ASSERT_FALSE(appFileHash(appId, aPath).isEmpty());
    ASSERT_FALSE(appFileHash(appId, bPath).isEmpty());

    // The text edited
    App app = m_confAppManager.appById(appId);
    app.appOriginPath = "C:\\mask\\**";

    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_FALSE(appFileHash(appId, aPath).isEmpty());
    ASSERT_TRUE(appFileHash(appId, bPath).isEmpty());

    // The Program deleted
    ASSERT_TRUE(m_confAppManager.deleteApps({ appId }));
    ASSERT_TRUE(appFileHash(appId, aPath).isEmpty());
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
    AppInfo appInfo;
    appInfo.fileKey = { .volumeSerial = 1, .fileId = 2 };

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

// The same publisher's update advances the snapshot; the former file stays accepted
TEST_F(AppFileManagerTest, updateAdvancesSnapshot)
{
    m_settings.iniOpt().setFileChangeAskMode(IniOptions::FileChangeAskAny);
    emit m_confManager.iniChanged();

    App app;
    app.appOriginPath = app.appPath = appPath;
    app.fileSnapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.productVersion = "1.0";
    appInfo.fileHash = "a";

    const AppFileSnapshot oldFile = appInfo.fileSnapshot();

    checkProcFile(1, appInfo, app.appId);

    // The update
    appInfo.productVersion = "2.0";
    appInfo.fileHash = "b";

    checkProcFile(2, appInfo, app.appId);
    ASSERT_FALSE(isAppAlerted(app.appId));

    const AppFileSnapshot snapshot = m_confAppManager.appById(app.appId).fileSnapshot;
    ASSERT_EQ(snapshot.version, "2.0");
    ASSERT_EQ(snapshot.hash, QByteArray("b"));
    ASSERT_EQ(snapshot.prevVersion, "1.0");
    ASSERT_EQ(snapshot.prevHash, QByteArray("a"));
    ASSERT_EQ(snapshot.acceptTime, app.fileSnapshot.acceptTime);
    ASSERT_FALSE(snapshot.updateTime.isNull());

    // The former file's running process
    const App updatedApp = m_appFileManager.driverApp(app.appId, appPath);
    ASSERT_FALSE(m_appFileManager.fileAnswer(oldFile, appPath, updatedApp).changed);

    // The same version's other content
    appInfo.fileHash = "c";

    checkProcFile(3, appInfo, app.appId);
    ASSERT_TRUE(isAppAlerted(app.appId));
    ASSERT_EQ(m_confAppManager.appById(app.appId).fileSnapshot.hash, QByteArray("b"));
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
    emit m_appInfoManager.lookupInfoUrgentFinished(path, AppInfo());
    ASSERT_TRUE(isAppAlerted(appId));
}

// The excluded files aren't covered by the publishers' Programs
TEST_F(AppFileManagerTest, excludedFilePublisher)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";

    ASSERT_TRUE(m_confAppManager.addPublisher(publisher));

    const AppFileSnapshot file = { .signer = publisher.signer };

    // By the Program the driver found for the file
    const auto filePublisherId = [&](const QString &path, qint64 appId = 0) {
        return m_appFileManager.fileAnswer(file, path, m_confAppManager.appById(appId))
                .publisher_id;
    };

    ASSERT_EQ(filePublisherId("C:\\test\\app.exe"), publisher.publisherId);
    ASSERT_EQ(filePublisherId("C:\\Windows\\System32\\RunDll32.exe"), 0);
    ASSERT_EQ(filePublisherId("C:\\test\\rundll32.exe"), 0);

    // The file's own Program
    const qint64 appId = addApp(
            FileUtil::normalizePath("C:\\Windows\\System32\\rundll32.exe"), publisher.publisherId);
    ASSERT_NE(appId, 0);
    ASSERT_EQ(filePublisherId("C:\\Windows\\System32\\RunDll32.exe", appId), publisher.publisherId);

    // A path line of a Program's text; not a publisher's mask, not found by the path
    const qint64 textAppId = addApp("C:\\tools\\**\nC:\\test\\rundll32.exe", publisher.publisherId);
    ASSERT_NE(textAppId, 0);
    ASSERT_EQ(filePublisherId("C:\\test\\rundll32.exe", textAppId), publisher.publisherId);
    ASSERT_EQ(filePublisherId("C:\\tools\\rundll32.exe"), 0);
}

// The preset publisher "Microsoft Windows" only by its roots, the other publishers by any root
TEST_F(AppFileManagerTest, windowsPublisherRoots)
{
    Publisher windowsPublisher = Publisher::windowsPublisher();
    ASSERT_TRUE(m_confAppManager.addPublisher(windowsPublisher));

    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    ASSERT_TRUE(m_confAppManager.addPublisher(publisher));

    const auto filePublisherId = [&](const QString &signer, const char *rootHex) {
        AppInfo appInfo;
        appInfo.signStatus = AppInfo::SignValid;
        appInfo.signer = signer;
        appInfo.signerRoot = QByteArray::fromHex(rootHex);

        return m_appFileManager.fileAnswer(appInfo.fileSnapshot(), appPath, App()).publisher_id;
    };

    constexpr char root2010[] = "3B1EFD3A66EA28B16697394703A72CA340A05BD5";
    constexpr char root2001[] = "CDD4EEAE6000AC7F40C3802C171E30148030C072";
    constexpr char root2011[] = "8F43288AD272F3103B6FB1428485EA3014C0BCFE";

    ASSERT_EQ(filePublisherId(windowsPublisher.signer, root2010), windowsPublisher.publisherId);
    ASSERT_EQ(filePublisherId(windowsPublisher.signer, root2001), windowsPublisher.publisherId);
    ASSERT_EQ(filePublisherId(windowsPublisher.signer, root2011), 0);
    ASSERT_EQ(filePublisherId(windowsPublisher.signer, ""), 0);

    ASSERT_EQ(filePublisherId(publisher.signer, root2011), publisher.publisherId);
    ASSERT_EQ(filePublisherId(publisher.signer, ""), publisher.publisherId);
}

// The file's change against the snapshot by the mode of asking again
TEST(AppFileSnapshotTest, isChanged)
{
    const AppFileSnapshot snapshot = { .version = "2.10.0.5", .signer = "CN=Test", .hash = "a" };

    AppFileSnapshot file = snapshot;
    file.hash = "b";

    // The same publisher's update
    file.version = "3.0.0.0";
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // The same version
    file.version = snapshot.version;
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // The downgrade
    file.version = "2.9.0.0";
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // An unparsable version
    file.version = "";
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // Another publisher
    file.signer = "CN=Other";
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskNever));

    // The same content
    file = snapshot;
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));
}

// The same valid publisher's update, the snapshot updated by it
TEST(AppFileSnapshotTest, isUpdate)
{
    const AppFileSnapshot snapshot = { .version = "2.10.0.5", .signer = "CN=Test", .hash = "a" };

    AppFileSnapshot file = { .version = "3.0", .signer = "CN=Test", .hash = "b" };
    ASSERT_TRUE(file.isUpdate(snapshot));

    const AppFileSnapshot updated = snapshot.updatedBy(file);
    ASSERT_EQ(updated.version, file.version);
    ASSERT_EQ(updated.hash, file.hash);
    ASSERT_EQ(updated.prevVersion, snapshot.version);
    ASSERT_EQ(updated.prevHash, snapshot.hash);
    ASSERT_FALSE(updated.updateTime.isNull());

    // The replaced file is accepted, also in the "any change" mode
    ASSERT_FALSE(snapshot.isUpdate(updated));
    ASSERT_FALSE(snapshot.isChanged(updated, IniOptions::FileChangeAskAny));

    // The same version
    file.version = snapshot.version;
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Another publisher
    file.version = "3.0";
    file.signer = "CN=Other";
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Unsigned
    file.signer.clear();
    ASSERT_FALSE(file.isUpdate(snapshot));

    // An unsigned file isn't accepted by an empty previous hash
    file.hash.clear();
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
}
