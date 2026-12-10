#pragma once

#include <thread>

#include <QFile>
#include <QSemaphore>
#include <QTemporaryDir>

#include <qt_windows.h>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <appinfo/appinfo.h>
#include <appinfo/appinfomanager.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/worker/workerjob.h>

namespace {

class BlockedJob : public WorkerJob
{
public:
    BlockedJob(QSemaphore &started, QSemaphore &release) :
        m_started(started), m_release(release) { }

    void doJob(WorkerManager * /*manager*/) override
    {
        m_started.release();
        m_release.acquire();
    }

private:
    QSemaphore &m_started;
    QSemaphore &m_release;
};

}

class AppInfoManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void AppInfoManagerTest::SetUp() { }

void AppInfoManagerTest::TearDown() { }

// Two workers' lookups of one path: the file is read once, its info and icon saved once
TEST_F(AppInfoManagerTest, lookupsOfOnePath)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfos[2];
    bool infoChanged[2] = {};
    std::atomic<int> readyCount = 0;

    const auto lookup = [&](int i) {
        for (++readyCount; readyCount < 2;) { }

        infoChanged[i] = manager.loadAppInfo(filePath, appInfos[i], /*withSign=*/true);
    };

    std::thread thread0(lookup, 0);
    std::thread thread1(lookup, 1);

    thread0.join();
    thread1.join();

    ASSERT_NE(infoChanged[0], infoChanged[1]);

    const qint64 iconId = appInfos[0].iconId;
    ASSERT_NE(iconId, 0);
    ASSERT_EQ(appInfos[1].iconId, iconId);

    ASSERT_EQ(DbQuery(manager.sqliteDb())
                      .sql("SELECT ref_count FROM icon WHERE icon_id = ?1;")
                      .vars({ iconId })
                      .execute()
                      .toInt(),
            1);
}

// An urgent lookup doesn't wait for the running long job of the clients' lookups
TEST_F(AppInfoManagerTest, urgentLookupBesideRunningJob)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    constexpr int timeoutMsecs = 5000;

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    QSemaphore started, release, finished, urgentFinished;

    AppInfoManager manager(":memory:");
    manager.setUp();

    QObject::connect(
            &manager, &AppInfoManager::lookupInfoFinished, &manager, [&] { finished.release(); },
            Qt::DirectConnection);
    QObject::connect(
            &manager, &AppInfoManager::lookupInfoUrgentFinished, &manager,
            [&] { urgentFinished.release(); }, Qt::DirectConnection);

    manager.enqueueJob(WorkerJobPtr(new BlockedJob(started, release)));
    ASSERT_TRUE(started.tryAcquire(1, timeoutMsecs));

    manager.lookupAppInfoUrgent(filePath);
    const bool urgentDone = urgentFinished.tryAcquire(1, timeoutMsecs);

    // The clients get the read file's info too
    const bool infoSent = finished.tryAcquire(1, 0);

    // The manager's destructor waits for the job
    release.release();

    ASSERT_TRUE(urgentDone);
    ASSERT_TRUE(infoSent);
}

// The lookups with the signature, the clients' ones too, verify an outdated one again, not on every
// check; a valid signature is taken from the cache
TEST_F(AppInfoManagerTest, outdatedSignature)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo validInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, validInfo, /*withSign=*/true));
    ASSERT_EQ(int(validInfo.signStatus), int(AppInfo::SignValid));

    bool infoChanged = false;

    // The cached status, checked the seconds ago
    const auto checkedStatus = [&](AppInfo::SignStatus status, int secs) {
        DbQuery(manager.sqliteDb())
                .sql("UPDATE app SET sign_status = ?1, sign_check_time = ?2, signer = 'CN=Old';")
                .vars({ int(status), DateUtil::now().addSecs(-secs) })
                .executeOk();

        AppInfo appInfo;
        infoChanged = manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);

        // The result is saved
        AppInfo dbInfo;
        manager.loadInfoFromDb(filePath, dbInfo);

        const bool isSaved = dbInfo.signStatus == appInfo.signStatus
                && dbInfo.signer == appInfo.signer && dbInfo.iconId == validInfo.iconId
                && dbInfo.fileHash == validInfo.fileHash;

        return isSaved ? int(appInfo.signStatus) : -1;
    };

    constexpr int hourSecs = 60 * 60;

    for (const auto status :
            { AppInfo::SignUnsigned, AppInfo::SignInvalid, AppInfo::SignUntrusted }) {
        ASSERT_EQ(checkedStatus(status, hourSecs / 2), int(status));
        ASSERT_FALSE(infoChanged);

        ASSERT_EQ(checkedStatus(status, 2 * hourSecs), int(AppInfo::SignValid));
        ASSERT_TRUE(infoChanged);

        // The clock is set back
        ASSERT_EQ(checkedStatus(status, -hourSecs), int(AppInfo::SignValid));
    }

    // A failed check is repeated at once
    ASSERT_EQ(checkedStatus(AppInfo::SignError, 0), int(AppInfo::SignValid));
    ASSERT_TRUE(infoChanged);

    // The valid signature isn't verified again
    ASSERT_EQ(checkedStatus(AppInfo::SignValid, 2 * hourSecs), int(AppInfo::SignValid));
    ASSERT_FALSE(infoChanged);

    AppInfo dbInfo;
    ASSERT_TRUE(manager.loadInfoFromDb(filePath, dbInfo));
    ASSERT_EQ(dbInfo.signer, "CN=Old");
}

// The unchanged file isn't read again, on a volume without USN too: there only its overwriting with
// the same size and modification time isn't noticed
TEST_F(AppInfoManagerTest, fileOfSameTime)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    const QDateTime modTime = DateUtil::now().addDays(-1);

    const auto writeFile = [&](const QString &path, const QByteArray &data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush()
                && file.setFileTime(modTime, QFileDevice::FileModificationTime);
    };

    AppInfoManager manager(":memory:");
    manager.setUp();

    const auto loadFile = [&](AppInfo &appInfo) {
        appInfo = {};
        return manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);
    };

    AppInfo appInfo;
    ASSERT_TRUE(writeFile(filePath, "test1"));
    ASSERT_TRUE(loadFile(appInfo));
    ASSERT_FALSE(loadFile(appInfo));

    const QByteArray fileHash = appInfo.fileHash;
    ASSERT_FALSE(fileHash.isEmpty());

    // Another file at the path
    const QString newPath = tempDir.filePath("new.exe");
    ASSERT_TRUE(writeFile(newPath, "test2"));
    ASSERT_TRUE(QFile::remove(filePath));
    ASSERT_TRUE(QFile::rename(newPath, filePath));

    ASSERT_TRUE(loadFile(appInfo));
    ASSERT_NE(appInfo.fileHash, fileHash);
    ASSERT_FALSE(loadFile(appInfo));

    // The overwritten file
    ASSERT_TRUE(writeFile(filePath, "test3"));
    ASSERT_EQ(loadFile(appInfo), appInfo.fileKey.hasUsn());
}

// The lookup without the signature doesn't hash the file; the next one with the signature does
TEST_F(AppInfoManagerTest, lookupWithoutSignature)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("cmd.exe");
    ASSERT_TRUE(QFile::copy("C:/Windows/System32/cmd.exe", filePath));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));
    ASSERT_TRUE(appInfo.isValid());
    ASSERT_FALSE(appInfo.productVersion.isEmpty());
    ASSERT_TRUE(appInfo.fileKey.hasUsn());
    ASSERT_FALSE(appInfo.isSignChecked());
    ASSERT_FALSE(appInfo.isFileRead());
    ASSERT_TRUE(appInfo.fileHash.isEmpty());

    // The info is fresh, not verified by the next such lookup
    ASSERT_FALSE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));
    ASSERT_FALSE(appInfo.isSignChecked());

    const qint64 iconId = appInfo.iconId;

    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/true));
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignValid));
    ASSERT_EQ(appInfo.fileHash.size(), 32);
    ASSERT_EQ(appInfo.iconId, iconId);

    AppInfo dbInfo;
    ASSERT_TRUE(manager.loadFreshInfoFromDb(filePath, dbInfo));
    ASSERT_EQ(dbInfo.fileHash, appInfo.fileHash);

    // An outdated signature isn't verified without the request
    DbQuery(manager.sqliteDb())
            .sql("UPDATE app SET sign_status = ?1, sign_check_time = 1;")
            .vars({ int(AppInfo::SignUnsigned) })
            .executeOk();

    ASSERT_FALSE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignUnsigned));
}

// The urgent lookup verifies the file looked up without the signature
TEST_F(AppInfoManagerTest, urgentLookupAfterUnsigned)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    constexpr int timeoutMsecs = 5000;

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));

    QSemaphore finished;
    AppInfo urgentInfo;

    QObject::connect(
            &manager, &AppInfoManager::lookupInfoUrgentFinished, &manager,
            [&](const QString & /*appPath*/, const AppInfo &info) {
                urgentInfo = info;
                finished.release();
            },
            Qt::DirectConnection);

    manager.lookupAppInfoUrgent(filePath);
    ASSERT_TRUE(finished.tryAcquire(1, timeoutMsecs));

    ASSERT_EQ(int(urgentInfo.signStatus), int(AppInfo::SignUnsigned));
    ASSERT_TRUE(urgentInfo.isFileRead());
    ASSERT_FALSE(urgentInfo.fileHash.isEmpty());
}

// The file locked since its lookup without the signature isn't taken as an unsigned one
TEST_F(AppInfoManagerTest, notVerifiedLockedFile)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));

    const HANDLE hFile = CreateFileW((LPCWSTR) filePath.utf16(), GENERIC_READ, /*share=*/0, nullptr,
            OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(hFile, INVALID_HANDLE_VALUE);

    manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);

    CloseHandle(hFile);

    ASSERT_TRUE(appInfo.isFileReadFailed());
}

// The info of a file which can't be read isn't fresh, but tells it
TEST_F(AppInfoManagerTest, unreadFile)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    const HANDLE hFile = CreateFileW((LPCWSTR) filePath.utf16(), GENERIC_READ, /*share=*/0, nullptr,
            OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(hFile, INVALID_HANDLE_VALUE);

    AppInfo appInfo;
    manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);

    AppInfo lockedInfo;
    const bool lockedFresh = manager.loadFreshInfoFromDb(filePath, lockedInfo);

    CloseHandle(hFile);

    ASSERT_TRUE(appInfo.isFileReadFailed());

    ASSERT_FALSE(lockedFresh);
    ASSERT_TRUE(lockedInfo.isFileReadFailed());

    // Not looked up yet
    ASSERT_FALSE(AppInfo().isFileReadFailed());

    // Unlocked
    manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);
    ASSERT_TRUE(appInfo.isFileRead());
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignUnsigned));
}

// The outdated signature of a file which can't be read stays
TEST_F(AppInfoManagerTest, outdatedSignatureLockedFile)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/true));
    ASSERT_EQ(int(appInfo.signStatus), int(AppInfo::SignUnsigned));

    DbQuery(manager.sqliteDb()).sql("UPDATE app SET sign_check_time = 1;").executeOk();

    const HANDLE hFile = CreateFileW((LPCWSTR) filePath.utf16(), GENERIC_READ, /*share=*/0, nullptr,
            OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(hFile, INVALID_HANDLE_VALUE);

    AppInfo lockedInfo;
    const bool infoChanged = manager.loadAppInfo(filePath, lockedInfo, /*withSign=*/true);

    CloseHandle(hFile);

    ASSERT_FALSE(infoChanged);
    ASSERT_EQ(int(lockedInfo.signStatus), int(AppInfo::SignUnsigned));
    ASSERT_EQ(lockedInfo.fileHash, appInfo.fileHash);
    ASSERT_TRUE(lockedInfo.fileKey.isSameContent(appInfo.fileKey));
}
