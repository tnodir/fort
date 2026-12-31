#pragma once

#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockappinfocache.h>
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
#include <conf/filtersimulator.h>
#include <conf/publisher.h>
#include <driver/drivercommon.h>
#include <driver/drivermanager.h>
#include <log/logentryprocsign.h>
#include <manager/envmanager.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

namespace {

inline constexpr char appPath[] = "C:\\test\\app.exe";
inline constexpr char maskFilePath[] = "C:\\mask\\app.exe";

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
    QByteArray appFileHash(qint64 appId, const QString &path);

    QString logProcSign(quint32 pid, const QString &path, qint64 appId, bool writable = false);
    void checkProcFile(
            quint32 pid, const AppInfo &appInfo, qint64 appId, const QString &path = appPath);

    void collectAnswers();
    bool waitAnswer(quint32 pid);
    bool checkMaskFile(quint32 pid, qint64 appId, const AppInfo &appInfo, quint64 fileId = 2);

    static AppInfo unreadInfo();
    static AppInfo readInfo();
    static AppInfo signedInfo(const QString &version, const QByteArray &fileHash);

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
    NiceMock<MockAppInfoCache> m_appInfoCache;
    NiceMock<MockAppInfoManager> m_appInfoManager;
    AppFileManager m_appFileManager;

    QHash<quint32, FORT_APP_FILE> m_answers; // by the processes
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
    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<AppInfoManager>(m_appInfoManager);
    m_ioc.set<AppFileManager>(m_appFileManager);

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

    if (publisherId != 0) {
        app.trustPublisher = true;
        app.setAction(App::ActionAsk);
    }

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

    AppInfo fileInfo = appInfo;
    fileInfo.fileKey.fileId = 1; // the file is read

    emit m_appInfoManager.lookupInfoUrgentFinished(procPath, fileInfo);
}

void AppFileManagerTest::collectAnswers()
{
    ON_CALL(m_driverManager, writePending(_, DriverCommon::ioctlSetProcPublisher()))
            .WillByDefault([&](QByteArray &buf, quint32 /*code*/) {
                const auto procs = reinterpret_cast<PCFORT_PROC_PUBLISHER>(buf.constData());
                const int count = int(buf.size() / sizeof(FORT_PROC_PUBLISHER));

                for (int i = 0; i < count; ++i) {
                    m_answers.insert(procs[i].process_id, procs[i].app_file);
                }

                return true;
            });
}

bool AppFileManagerTest::waitAnswer(quint32 pid)
{
    return QTest::qWaitFor([&] { return m_answers.contains(pid); }, 1000);
}

bool AppFileManagerTest::checkMaskFile(
        quint32 pid, qint64 appId, const AppInfo &appInfo, quint64 fileId)
{
    LogEntryProcSign entry(pid, maskFilePath);
    entry.setAppId(appId);
    entry.setVolumeSerial(1);
    entry.setFileId(fileId);

    m_appFileManager.logProcSign(entry);

    // A file not read or another one is looked up again
    emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), appInfo);
    emit m_appInfoManager.lookupInfoUrgentFinished(entry.path(), appInfo);

    return waitAnswer(pid);
}

AppInfo AppFileManagerTest::unreadInfo()
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignError;

    return appInfo;
}

AppInfo AppFileManagerTest::readInfo()
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignUnsigned;
    appInfo.fileHash = "a";
    appInfo.fileKey = { .volumeSerial = 1, .fileId = 2 };

    return appInfo;
}

AppInfo AppFileManagerTest::signedInfo(const QString &version, const QByteArray &fileHash)
{
    AppInfo appInfo = readInfo();
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test";
    appInfo.productVersion = version;
    appInfo.fileHash = fileHash;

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

// The first snapshot of a Program with a publisher
TEST_F(AppFileManagerTest, firstSnapshotPublisher)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const qint64 appId = addApp(appPath, publisher.publisherId);
    ASSERT_NE(appId, 0);

    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Other, O=Other Inc, C=US";
    appInfo.signerRoot = QByteArray::fromHex(testRoot);
    appInfo.fileHash = "hash";

    // Another publisher's file
    checkProcFile(1, appInfo, appId);
    ASSERT_TRUE(m_confAppManager.appById(appId).fileSnapshot.isEmpty());

    // The publisher's file
    appInfo.signer = publisher.signer;

    checkProcFile(2, appInfo, appId);
    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.signer, publisher.signer);
}

// The first snapshot isn't taken of a file whose signature's check failed: its signer isn't known
TEST_F(AppFileManagerTest, firstSnapshotSignError)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    const qint64 maskAppId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(maskAppId, 0);

    collectAnswers();

    AppInfo appInfo = readInfo();
    appInfo.signStatus = AppInfo::SignError;

    checkProcFile(1, appInfo, appId);
    ASSERT_TRUE(m_confAppManager.appById(appId).fileSnapshot.isEmpty());

    ASSERT_TRUE(checkMaskFile(2, maskAppId, appInfo));
    ASSERT_FALSE(m_answers[2].unverified);
    ASSERT_FALSE(m_answers[2].changed);
    ASSERT_TRUE(appFileHash(maskAppId, maskFilePath).isEmpty());

    // The same file's next check
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test, O=Test Inc, C=US";
    appInfo.signerRoot = QByteArray::fromHex(testRoot);

    checkProcFile(3, appInfo, appId);
    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.signer, appInfo.signer);

    ASSERT_TRUE(checkMaskFile(4, maskAppId, appInfo));
    ASSERT_FALSE(m_answers[4].changed);
    ASSERT_EQ(appFileHash(maskAppId, maskFilePath), appInfo.fileHash);
}

// The snapshot of an unsigned file takes its signer found later, e.g. by an installed catalog
TEST_F(AppFileManagerTest, signedLaterSnapshot)
{
    const qint64 appId = addApp(appPath, /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    AppInfo appInfo = readInfo();
    appInfo.productVersion = "1.0";

    checkProcFile(1, appInfo, appId);

    const AppFileSnapshot unsignedSnapshot = m_confAppManager.appById(appId).fileSnapshot;
    ASSERT_EQ(unsignedSnapshot.hash, appInfo.fileHash);
    ASSERT_TRUE(unsignedSnapshot.signer.isEmpty());

    // The same file
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = "CN=Test, O=Test Inc, C=US";
    appInfo.signerRoot = QByteArray::fromHex(testRoot);

    checkProcFile(2, appInfo, appId);
    ASSERT_FALSE(isAppAlerted(appId));

    const AppFileSnapshot snapshot = m_confAppManager.appById(appId).fileSnapshot;
    ASSERT_EQ(snapshot.signer, appInfo.signer);
    ASSERT_EQ(snapshot.signerRoot, testRoot);
    ASSERT_EQ(snapshot.signStatus, qint8(AppInfo::SignValid));
    ASSERT_EQ(snapshot.hash, unsignedSnapshot.hash);
    ASSERT_EQ(snapshot.acceptTime, unsignedSnapshot.acceptTime);
    ASSERT_TRUE(snapshot.updateTime.isNull());

    // The same publisher's update isn't a change
    appInfo.productVersion = "2.0";
    appInfo.fileHash = "b";

    checkProcFile(3, appInfo, appId);
    ASSERT_FALSE(isAppAlerted(appId));
    ASSERT_EQ(m_confAppManager.appById(appId).fileSnapshot.hash, QByteArray("b"));

    // A signed snapshot keeps its signer
    appInfo.signer = "CN=Other, O=Other Inc, C=US";

    checkProcFile(4, appInfo, appId);
    ASSERT_NE(m_confAppManager.appById(appId).fileSnapshot.signer, appInfo.signer);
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

    const App alertedApp = m_confAppManager.appById(appId);
    ASSERT_EQ(alertedApp.alertFilePath, FileUtil::normalizePath(aPath));
    ASSERT_EQ(alertedApp.fileSnapshot.hash, QByteArray("a"));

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

    const AppInfo appInfo = readInfo();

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
    const qint64 appId = addApp(appPath, /*publisherId=*/0);
    const qint64 trustedAppId = addApp("C:\\test\\trusted.exe", /*publisherId=*/1);
    const qint64 noChecksAppId = addApp("C:\\test\\nochecks.exe", /*publisherId=*/0);
    ASSERT_NE(appId, 0);
    ASSERT_NE(trustedAppId, 0);
    ASSERT_NE(noChecksAppId, 0);

    // The snapshot to compare the file with
    checkProcFile(3, readInfo(), appId);

    EXPECT_CALL(m_driverManager, writeApp(_, false)).WillOnce(Return(true));

    logProcSign(1, appPath, appId, /*writable=*/true);
    ASSERT_TRUE(isAppAlerted(appId));

    // The trusted publisher's file is only logged
    logProcSign(4, "C:\\test\\trusted.exe", trustedAppId, /*writable=*/true);
    ASSERT_FALSE(isAppAlerted(trustedAppId));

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

// A mask's file which can't be read: not changed while the mask has no snapshot of it
TEST_F(AppFileManagerTest, answerUnreadMaskFile)
{
    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    collectAnswers();

    ASSERT_TRUE(checkMaskFile(1, appId, unreadInfo()));
    ASSERT_FALSE(m_answers[1].unverified);
    ASSERT_FALSE(m_answers[1].changed);
    ASSERT_TRUE(appFileHash(appId, maskFilePath).isEmpty());
    ASSERT_FALSE(isAppAlerted(appId));

    // Another file of the path
    ASSERT_TRUE(checkMaskFile(2, appId, readInfo(), /*fileId=*/3));
    ASSERT_TRUE(m_answers[2].unverified);
    ASSERT_TRUE(isAppAlerted(appId));
    ASSERT_TRUE(m_confAppManager.clearAlerts());

    // Without the mask's Program, e.g. of a mask with a publisher
    ASSERT_TRUE(checkMaskFile(3, /*appId=*/0, unreadInfo()));
    ASSERT_TRUE(m_answers[3].unverified);

    // The file is read: its snapshot is taken
    ASSERT_TRUE(checkMaskFile(4, appId, readInfo()));
    ASSERT_FALSE(m_answers[4].unverified);
    ASSERT_EQ(appFileHash(appId, maskFilePath), QByteArray("a"));
    ASSERT_FALSE(isAppAlerted(appId));

    // Can't be compared with the snapshot
    ASSERT_TRUE(checkMaskFile(5, appId, unreadInfo()));
    ASSERT_TRUE(m_answers[5].unverified);
    ASSERT_TRUE(isAppAlerted(appId));

    // The driver doesn't know the process's file
    ASSERT_TRUE(checkMaskFile(6, appId, unreadInfo(), /*fileId=*/0));
    ASSERT_TRUE(m_answers[6].unverified);
    ASSERT_FALSE(m_answers[6].changed);

    // The snapshots are forgotten: the running processes pass too
    m_answers.clear();
    ASSERT_TRUE(m_confAppManager.acceptAppFileChanges(appId));
    ASSERT_TRUE(waitAnswer(6));
    ASSERT_FALSE(m_answers[5].unverified);
    ASSERT_FALSE(m_answers[6].unverified);
    ASSERT_FALSE(isAppAlerted(appId));

    // A mask with a publisher
    App app;
    app.isWildcard = true;
    ASSERT_FALSE(AppFileManager::unreadFileAnswer(app).unverified);

    app.publisherId = 1;
    ASSERT_TRUE(AppFileManager::unreadFileAnswer(app).unverified);
}

// The recheck doesn't compare a mask's file without a hash with the snapshot taken later
TEST_F(AppFileManagerTest, recheckUnhashedMaskFile)
{
    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    collectAnswers();

    ASSERT_TRUE(checkMaskFile(1, appId, unreadInfo()));

    // The driver doesn't know the process's file
    ASSERT_TRUE(checkMaskFile(2, appId, unreadInfo(), /*fileId=*/0));
    ASSERT_FALSE(m_answers[2].unverified);
    ASSERT_FALSE(m_answers[2].changed);

    // The file is opened, but its hash isn't calculated
    AppInfo unhashedInfo = readInfo();
    unhashedInfo.signStatus = AppInfo::SignError;
    unhashedInfo.fileHash.clear();

    ASSERT_TRUE(checkMaskFile(5, appId, unhashedInfo));
    ASSERT_FALSE(m_answers[5].unverified);
    ASSERT_FALSE(m_answers[5].changed);

    // The snapshot
    ASSERT_TRUE(checkMaskFile(3, appId, readInfo()));
    ASSERT_FALSE(appFileHash(appId, maskFilePath).isEmpty());

    AppInfo signedInfo = readInfo();
    signedInfo.signStatus = AppInfo::SignValid;
    signedInfo.signer = "CN=Test, O=Test Inc, C=US";
    signedInfo.signerRoot = QByteArray::fromHex(testRoot);

    ASSERT_TRUE(checkMaskFile(4, /*appId=*/0, signedInfo));
    ASSERT_EQ(m_answers[4].publisher_id, 0);

    m_answers.clear();

    // The last process's new answer proves the recheck of all the processes
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(waitAnswer(4));
    ASSERT_EQ(m_answers[4].publisher_id, publisher.publisherId);

    ASSERT_FALSE(m_answers.contains(1));
    ASSERT_FALSE(m_answers.contains(2));
    ASSERT_FALSE(m_answers.contains(5));
    ASSERT_FALSE(isAppAlerted(appId));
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

// The same publisher's update advances the snapshot; the former file's new process is a downgrade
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
    ASSERT_EQ(snapshot.acceptTime, app.fileSnapshot.acceptTime);
    ASSERT_FALSE(snapshot.updateTime.isNull());

    // The former file
    const App updatedApp = m_appFileManager.checkedApp(app.appId, appPath, /*inherited=*/false);
    ASSERT_TRUE(m_appFileManager.fileAnswer(oldFile, appPath, updatedApp).changed);

    // The same version's other content
    appInfo.fileHash = "c";

    checkProcFile(3, appInfo, app.appId);
    ASSERT_TRUE(isAppAlerted(app.appId));
    ASSERT_EQ(m_confAppManager.appById(app.appId).fileSnapshot.hash, QByteArray("b"));
}

// The replaced file's running process isn't cut by the update, its new process is
TEST_F(AppFileManagerTest, replacedFileProcs)
{
    App app;
    app.appOriginPath = app.appPath = appPath;
    app.fileSnapshot = { .version = "1.0", .signer = "CN=Test", .hash = "a" };

    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    collectAnswers();

    checkProcFile(1, signedInfo("1.0", "a"), app.appId);
    checkProcFile(2, signedInfo("2.0", "b"), app.appId);
    ASSERT_TRUE(waitAnswer(1));
    ASSERT_EQ(m_confAppManager.appById(app.appId).fileSnapshot.version, "2.0");

    checkProcFile(3, signedInfo("1.0", "a"), app.appId);
    ASSERT_TRUE(waitAnswer(3));
    ASSERT_TRUE(m_answers[3].changed);
    ASSERT_TRUE(isAppAlerted(app.appId));

    // The last process's new answer proves the recheck of all the processes
    AppInfo otherInfo = signedInfo("1.0", "c");
    otherInfo.signer = "CN=Test, O=Test Inc, C=US";
    otherInfo.signerRoot = QByteArray::fromHex(testRoot);

    checkProcFile(4, otherInfo, /*appId=*/0, "C:\\test\\other.exe");
    ASSERT_TRUE(waitAnswer(4));

    m_answers.clear();

    addTestPublisher();
    ASSERT_TRUE(waitAnswer(4));
    ASSERT_FALSE(m_answers.contains(1));
    ASSERT_FALSE(m_answers.contains(2));
    ASSERT_FALSE(m_answers.contains(3));
}

// An older version of the mask's known file isn't taken by another path, till the user accepts it
TEST_F(AppFileManagerTest, maskFileDowngrade)
{
    const QString newPath = "C:\\mask\\2.0\\app.exe";
    const QString oldPath = "C:\\mask\\1.0\\app.exe";
    const QString otherPath = "C:\\mask\\1.0\\otherapp.exe";

    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    const qint64 otherAppId = addApp("C:\\mask2\\**", /*publisherId=*/0);
    ASSERT_NE(otherAppId, 0);

    collectAnswers();

    const AppInfo newInfo = signedInfo("2.0", "b");
    const AppInfo oldInfo = signedInfo("1.0", "a");

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault([&](const QString &path, AppInfo &info) {
                info = path.contains("2.0") ? newInfo : oldInfo;
                return true;
            });

    checkProcFile(1, newInfo, appId, newPath);
    ASSERT_EQ(appFileHash(appId, newPath), newInfo.fileHash);

    // Another name's, another publisher's and another Program's files
    checkProcFile(2, oldInfo, appId, otherPath);
    ASSERT_EQ(appFileHash(appId, otherPath), oldInfo.fileHash);

    AppInfo otherInfo = oldInfo;
    otherInfo.signer = "CN=Other";
    checkProcFile(3, otherInfo, appId, "C:\\mask\\other\\app.exe");
    ASSERT_FALSE(appFileHash(appId, "C:\\mask\\other\\app.exe").isEmpty());

    checkProcFile(4, oldInfo, otherAppId, "C:\\mask2\\app.exe");
    ASSERT_FALSE(appFileHash(otherAppId, "C:\\mask2\\app.exe").isEmpty());
    ASSERT_FALSE(isAppAlerted(appId));

    // The older version
    checkProcFile(5, oldInfo, appId, oldPath);
    ASSERT_TRUE(waitAnswer(5));
    ASSERT_TRUE(m_answers[5].changed);
    ASSERT_TRUE(isAppAlerted(appId));
    ASSERT_TRUE(appFileHash(appId, oldPath).isEmpty());

    // The user accepts it: it's taken with its newer version running
    m_answers.clear();
    ASSERT_TRUE(m_confAppManager.acceptAppFileChanges(appId));
    ASSERT_TRUE(waitAnswer(5));
    ASSERT_FALSE(m_answers[5].changed);
    ASSERT_EQ(appFileHash(appId, oldPath), oldInfo.fileHash);

    checkProcFile(6, newInfo, appId, newPath);
    checkProcFile(7, oldInfo, appId, oldPath);
    ASSERT_TRUE(waitAnswer(7));
    ASSERT_FALSE(m_answers[7].changed);
    ASSERT_FALSE(isAppAlerted(appId));
}

// The deleted files' snapshots of a mask, but of the highest version
TEST_F(AppFileManagerTest, purgeMaskFiles)
{
    const QString dirPath = FileUtil::toNativeSeparators(m_tempDir.path());
    const QString missingPath = dirPath + "\\missing\\app.exe";
    const QString unsignedPath = dirPath + "\\missing\\unsigned.exe";
    const QString newestPath = dirPath + "\\newest\\app.exe";
    const QString filePath = dirPath + "\\file.exe";
    const QString exactPath = FileUtil::normalizePath(dirPath + "\\exact.exe");
    const QString devicePath = "\\Device\\Mup\\server\\file.exe";

    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    const qint64 appId = addApp(dirPath + "\\**\n" + devicePath + "*", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    const qint64 exactAppId = addApp(exactPath, /*publisherId=*/0);
    ASSERT_NE(exactAppId, 0);

    checkProcFile(1, signedInfo("1.0", "a"), appId, missingPath);
    checkProcFile(2, signedInfo("2.0", "b"), appId, newestPath);
    checkProcFile(3, readInfo(), appId, unsignedPath);
    checkProcFile(4, readInfo(), appId, filePath);
    checkProcFile(5, readInfo(), appId, devicePath);
    checkProcFile(6, readInfo(), exactAppId, exactPath);

    ASSERT_FALSE(appFileHash(appId, missingPath).isEmpty());
    ASSERT_FALSE(appFileHash(appId, unsignedPath).isEmpty());
    ASSERT_FALSE(appFileHash(exactAppId, exactPath).isEmpty());

    ASSERT_TRUE(m_confAppManager.purgeAppFiles());

    ASSERT_TRUE(appFileHash(appId, missingPath).isEmpty());
    ASSERT_TRUE(appFileHash(appId, unsignedPath).isEmpty());
    ASSERT_FALSE(appFileHash(appId, newestPath).isEmpty());
    ASSERT_FALSE(appFileHash(appId, filePath).isEmpty());
    ASSERT_FALSE(appFileHash(appId, devicePath).isEmpty());
    ASSERT_FALSE(appFileHash(exactAppId, exactPath).isEmpty());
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

    // The last Program alerted again proves the recheck of the formerly updated ones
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

// The excluded files have their publisher, but aren't covered by the trusted publishers
TEST_F(AppFileManagerTest, excludedFilePublisher)
{
    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const AppFileSnapshot file = { .signer = publisher.signer, .signerRoot = testRoot };

    const auto isUntrusted = [&](const QString &path) {
        const FORT_APP_FILE answer = m_appFileManager.fileAnswer(file, path, App());

        EXPECT_EQ(answer.publisher_id, publisher.publisherId);

        return bool(answer.untrusted);
    };

    ASSERT_FALSE(isUntrusted("C:\\test\\app.exe"));
    ASSERT_TRUE(isUntrusted("C:\\Windows\\System32\\RunDll32.exe"));
    ASSERT_TRUE(isUntrusted("C:\\test\\rundll32.exe"));
}

// A publisher only by its roots: another root's certificate of its signer isn't its
TEST_F(AppFileManagerTest, publisherRoots)
{
    Publisher windowsPublisher = Publisher::knownPublishers().constFirst();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(windowsPublisher));

    const Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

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

// A Program's update or deletion rechecks its own processes only
TEST_F(AppFileManagerTest, recheckUpdatedApp)
{
    const AppFileSnapshot otherFile = { .version = "1.0", .signer = "CN=Other", .hash = "b" };

    App maskApp = m_confAppManager.appById(addApp("C:\\mask\\**", /*publisherId=*/0));
    App app = m_confAppManager.appById(addApp(appPath, /*publisherId=*/0));

    collectAnswers();

    checkProcFile(1, signedInfo("1.0", "a"), maskApp.appId, maskFilePath);
    checkProcFile(2, signedInfo("1.0", "a"), app.appId);
    QTest::qWait(200); // for the recheck by the added Programs

    // Saved without a signal: seen by the mask's process's recheck only
    maskApp.fileSnapshot = otherFile;
    ASSERT_TRUE(
            m_confAppManager.updateAppFileSnapshot(maskApp, FileUtil::normalizePath(maskFilePath)));

    m_answers.clear();

    app.fileSnapshot = otherFile;
    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_TRUE(waitAnswer(2) && m_answers[2].changed);
    ASSERT_FALSE(m_answers.contains(1));

    m_answers.clear();

    ASSERT_TRUE(m_confAppManager.deleteApps({ app.appId }));
    ASSERT_TRUE(waitAnswer(2) && !m_answers[2].changed);
    ASSERT_FALSE(m_answers.contains(1));

    // The publishers' change rechecks all the processes
    addTestPublisher();
    ASSERT_TRUE(waitAnswer(1) && m_answers[1].changed);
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

// The simulator waits for an outdated signature's check, but takes the failed one
TEST_F(AppFileManagerTest, simulateOutdatedSignature)
{
    AppInfo appInfo = readInfo();

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault([&](const QString & /*appPath*/, AppInfo &info) {
                info = appInfo;
                return true;
            });

    const auto simConnFile = [&] {
        FilterSimConn simConn;
        simConn.appPath = appPath;
        FilterSimulator::fillConnFile(simConn, /*appId=*/0);
        return simConn;
    };

    appInfo.signCheckTime = DateUtil::now();

    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent(_)).Times(0);
    ASSERT_FALSE(simConnFile().conn.file_unknown);
    Mock::VerifyAndClearExpectations(&m_appInfoManager);

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault([&](const QString & /*appPath*/, AppInfo &info) {
                info = appInfo;
                return true;
            });

    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent(QString(appPath))).Times(2);

    appInfo.signCheckTime = DateUtil::now().addDays(-1);
    ASSERT_TRUE(simConnFile().conn.file_unknown);

    appInfo.signStatus = AppInfo::SignError;

    const FilterSimConn simConn = simConnFile();
    ASSERT_FALSE(simConn.conn.file_unknown);
    ASSERT_TRUE(simConn.file.unverified);
}

// The simulator answers a file, which the Service doesn't see, as an unread one
TEST_F(AppFileManagerTest, simulateMissingFile)
{
    const qint64 appId = addApp("C:\\mask\\**", /*publisherId=*/0);
    ASSERT_NE(appId, 0);

    const auto simConnFile = [&](quint32 connAppId) {
        FilterSimConn simConn;
        simConn.appPath = maskFilePath;
        FilterSimulator::fillConnFile(simConn, connAppId);
        return simConn;
    };

    const FilterSimConn simConn = simConnFile(/*connAppId=*/0);
    ASSERT_FALSE(simConn.conn.file_unknown);
    ASSERT_TRUE(simConn.file.unverified);

    // Nothing to be compared with
    const FilterSimConn maskConn = simConnFile(appId);
    ASSERT_FALSE(maskConn.conn.file_unknown);
    ASSERT_FALSE(maskConn.file.unverified);
    ASSERT_FALSE(maskConn.file.changed);
}

// The simulator doesn't take a file looked up without its signature as unsigned
TEST_F(AppFileManagerTest, simulateNotVerifiedFile)
{
    AppInfo appInfo = readInfo();
    appInfo.signStatus = AppInfo::SignNone;
    appInfo.fileHash.clear();

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault(DoAll(SetArgReferee<1>(appInfo), Return(true)));

    EXPECT_CALL(m_appInfoManager, lookupAppInfoUrgent(QString(appPath))).Times(1);

    FilterSimConn simConn;
    simConn.appPath = appPath;

    FilterSimulator::fillConnFile(simConn, /*appId=*/0);
    ASSERT_TRUE(simConn.conn.file_unknown);
}

// The given values override the file's answer
TEST_F(AppFileManagerTest, simulateFileOverrides)
{
    AppInfo appInfo = readInfo();
    appInfo.signStatus = AppInfo::SignError; // unverified

    ON_CALL(m_appInfoManager, loadFreshInfoFromDb)
            .WillByDefault([&](const QString & /*appPath*/, AppInfo &info) {
                info = appInfo;
                return true;
            });

    FilterSimConn simConn;
    simConn.appPath = appPath;

    FilterSimulator::fillConnFile(simConn, /*appId=*/0);
    ASSERT_TRUE(simConn.file.unverified);

    simConn.fileUnverified = false;
    simConn.publisherId = 1;

    FilterSimulator::fillConnFile(simConn, /*appId=*/0);
    ASSERT_FALSE(simConn.file.unverified);
    ASSERT_EQ(simConn.file.publisher_id, 1);

    simConn.fileUnverified = true;

    FilterSimulator::fillConnFile(simConn, /*appId=*/0);
    ASSERT_TRUE(simConn.file.unverified);
    ASSERT_EQ(simConn.file.publisher_id, 0);
}

// The running process's file isn't the publisher's by its removed root
TEST_F(AppFileManagerTest, recheckRemovedPublisherRoot)
{
    Publisher publisher = addTestPublisher();
    ASSERT_TRUE(publisher.isValid());

    const QByteArray otherRoot = "89ABCDEF0123456789ABCDEF0123456789ABCDEF";
    publisher.roots.append(otherRoot);
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const qint64 appId = addApp("C:\\mask\\app.exe", publisher.publisherId);
    ASSERT_NE(appId, 0);

    collectAnswers();

    AppInfo signedInfo = readInfo();
    signedInfo.signStatus = AppInfo::SignValid;
    signedInfo.signer = publisher.signer;
    signedInfo.signerRoot = QByteArray::fromHex(otherRoot);

    ASSERT_TRUE(checkMaskFile(1, appId, signedInfo));
    ASSERT_EQ(m_answers[1].publisher_id, publisher.publisherId);
    ASSERT_FALSE(isAppAlerted(appId));

    m_answers.clear();

    publisher.removeRoots({ otherRoot });
    ASSERT_TRUE(m_confPublisherManager.updatePublisherRoots(publisher));

    ASSERT_TRUE(waitAnswer(1));
    ASSERT_EQ(m_answers[1].publisher_id, 0);
    ASSERT_TRUE(isAppAlerted(appId));
}
