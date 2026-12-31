#pragma once

#include <thread>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSemaphore>
#include <QTemporaryDir>

#include <qt_windows.h>

#include <winioctl.h>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <appinfo/appinfo.h>
#include <appinfo/appinfomanager.h>
#include <util/classhelpers.h>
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

// Holds the next opening of the file for reading or writing till its close(). The reads of the
// file's attributes only aren't held.
class FileOpenLock
{
public:
    explicit FileOpenLock(const QString &filePath);
    ~FileOpenLock();
    CLASS_DELETE_COPY_MOVE(FileOpenLock)

    bool isLocked() const { return m_isLocked; }

    bool waitOpening(DWORD timeoutMsecs) const;

    bool rewriteFile(const QByteArray &data) const;

    void close();

private:
    bool m_isLocked = false;

    HANDLE m_file = INVALID_HANDLE_VALUE;

    OVERLAPPED m_overlapped = {};
};

FileOpenLock::FileOpenLock(const QString &filePath)
{
    m_overlapped.hEvent = CreateEventW(nullptr, /*manualReset=*/TRUE, FALSE, nullptr);

    m_file = CreateFileW((LPCWSTR) filePath.utf16(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED, nullptr);

    m_isLocked = !DeviceIoControl(m_file, FSCTL_REQUEST_BATCH_OPLOCK, nullptr, 0, nullptr, 0,
                         nullptr, &m_overlapped)
            && GetLastError() == ERROR_IO_PENDING;
}

FileOpenLock::~FileOpenLock()
{
    close();

    // The lock's request is ended by the closed file
    if (m_isLocked) {
        WaitForSingleObject(m_overlapped.hEvent, INFINITE);
    }

    CloseHandle(m_overlapped.hEvent);
}

bool FileOpenLock::waitOpening(DWORD timeoutMsecs) const
{
    return WaitForSingleObject(m_overlapped.hEvent, timeoutMsecs) == WAIT_OBJECT_0;
}

bool FileOpenLock::rewriteFile(const QByteArray &data) const
{
    OVERLAPPED overlapped = {};
    overlapped.hEvent = CreateEventW(nullptr, /*manualReset=*/TRUE, FALSE, nullptr);

    DWORD size = 0;
    const bool ok = (WriteFile(m_file, data.constData(), DWORD(data.size()), nullptr, &overlapped)
                            || GetLastError() == ERROR_IO_PENDING)
            && GetOverlappedResult(m_file, &overlapped, &size, /*wait=*/TRUE);

    CloseHandle(overlapped.hEvent);

    return ok && size == DWORD(data.size());
}

void FileOpenLock::close()
{
    if (m_file != INVALID_HANDLE_VALUE) {
        CloseHandle(m_file);
        m_file = INVALID_HANDLE_VALUE;
    }
}

QByteArray sha256(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}

QByteArray savedContentHash(AppInfoManager &manager, const QString &appPath)
{
    AppInfo appInfo;
    manager.loadInfoFromDb(appPath, appInfo);

    return appInfo.contentHash;
}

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

// The whole file's hash is calculated by the request only, once for the unchanged file
TEST_F(AppInfoManagerTest, contentHash)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo signInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, signInfo, /*withSign=*/true));
    ASSERT_TRUE(signInfo.contentHash.isEmpty());

    AppInfo appInfo;
    ASSERT_FALSE(manager.loadContentHash(filePath, appInfo));
    ASSERT_EQ(appInfo.contentHash, sha256("test"));
    ASSERT_EQ(appInfo.iconId, signInfo.iconId);
    ASSERT_EQ(savedContentHash(manager, filePath), appInfo.contentHash);

    // Taken from the DB, kept by the signature's check
    const QByteArray keptHash(32, 'a');
    DbQuery(manager.sqliteDb())
            .sql("UPDATE app SET content_hash = ?1, sign_check_time = 1;")
            .vars({ keptHash })
            .executeOk();

    manager.loadAppInfo(filePath, signInfo, /*withSign=*/true);
    ASSERT_GT(signInfo.signCheckTime.toMSecsSinceEpoch(), 1);
    ASSERT_EQ(savedContentHash(manager, filePath), keptHash);

    ASSERT_FALSE(manager.loadContentHash(filePath, appInfo));
    ASSERT_EQ(appInfo.contentHash, keptHash);

    // Changed
    ASSERT_TRUE(FileUtil::writeFile(filePath, "1234"));

    ASSERT_TRUE(manager.loadContentHash(filePath, appInfo));
    ASSERT_EQ(appInfo.contentHash, sha256("1234"));
    ASSERT_EQ(savedContentHash(manager, filePath), appInfo.contentHash);

    // Deleted
    ASSERT_TRUE(QFile::remove(filePath));

    manager.loadContentHash(filePath, appInfo);
    ASSERT_TRUE(appInfo.contentHash.isEmpty());
}

// VirusTotal's answer is of the hashed content: it's kept till the file's change
TEST_F(AppInfoManagerTest, virusTotalReport)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo finishedInfo;
    int finishedCount = 0;
    QObject::connect(&manager, &AppInfoManager::lookupInfoFinished, &manager,
            [&](const QString & /*appPath*/, const AppInfo &info) {
                finishedInfo = info;
                ++finishedCount;
            });

    const VirusTotalReport report = {
        .status = VirusTotalReport::StatusFound,
        .maliciousCount = 2,
        .suspiciousCount = 1,
        .totalCount = 72,
        .analysisTime = 100,
        .checkTime = 200,
    };

    // The content's hash isn't known yet
    AppInfo appInfo;
    manager.loadAppInfo(filePath, appInfo, /*withSign=*/false);
    manager.saveVirusTotalReport(filePath, sha256("test"), report);
    ASSERT_EQ(finishedCount, 0);

    manager.loadContentHash(filePath, appInfo);

    // Of another content
    manager.saveVirusTotalReport(filePath, sha256("1234"), report);
    ASSERT_EQ(finishedCount, 0);

    manager.saveVirusTotalReport(filePath, sha256("test"), report);
    ASSERT_EQ(finishedCount, 1);
    ASSERT_EQ(finishedInfo.virusTotalReport.status, VirusTotalReport::StatusFound);
    ASSERT_EQ(finishedInfo.virusTotalReport.maliciousCount, 2);
    ASSERT_EQ(finishedInfo.virusTotalReport.suspiciousCount, 1);
    ASSERT_EQ(finishedInfo.virusTotalReport.totalCount, 72);
    ASSERT_EQ(finishedInfo.virusTotalReport.analysisTime, 100);
    ASSERT_EQ(finishedInfo.virusTotalReport.checkTime, 200);
    ASSERT_EQ(finishedInfo.contentHash, sha256("test"));
    ASSERT_TRUE(finishedInfo.fileKey.isSameContent(appInfo.fileKey));
    ASSERT_EQ(finishedInfo.fileModTime, appInfo.fileModTime);
    ASSERT_EQ(finishedInfo.iconId, appInfo.iconId);

    // The same check's report isn't told again
    manager.saveVirusTotalReport(filePath, sha256("test"), report);
    ASSERT_EQ(finishedCount, 1);

    // A failure doesn't replace it, the signature's check keeps it
    manager.saveVirusTotalReport(
            filePath, sha256("test"), { .status = VirusTotalReport::StatusNoAnswer });
    ASSERT_EQ(finishedCount, 1);

    manager.loadAppInfo(filePath, appInfo, /*withSign=*/true);
    ASSERT_TRUE(appInfo.isSignChecked());
    ASSERT_EQ(appInfo.virusTotalReport.totalCount, 72);

    // Changed
    ASSERT_TRUE(FileUtil::writeFile(filePath, "1234"));

    manager.loadContentHash(filePath, appInfo);
    ASSERT_EQ(appInfo.contentHash, sha256("1234"));
    ASSERT_EQ(appInfo.virusTotalReport.status, VirusTotalReport::StatusNone);
}

// The file is changed before its opening for the hash: the info read before isn't of its content
TEST_F(AppInfoManagerTest, contentHashOfRewrittenFile)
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
    QObject::connect(
            &manager, &AppInfoManager::lookupInfoFinished, &manager, [&] { finished.release(); },
            Qt::DirectConnection);

    FileOpenLock lock(filePath);
    ASSERT_TRUE(lock.isLocked());

    std::thread thread([&] { manager.loadContentHash(filePath, appInfo); });

    const bool isOpening = lock.waitOpening(timeoutMsecs);

    // The other lookups of the path don't wait for the hash
    manager.lookupAppInfo(filePath, /*withSign=*/false);
    const bool isLookedUp = finished.tryAcquire(1, timeoutMsecs);

    const bool isRewritten = lock.rewriteFile("1234");

    lock.close();
    thread.join();

    ASSERT_TRUE(isOpening);
    ASSERT_TRUE(isLookedUp);
    ASSERT_TRUE(isRewritten);

    ASSERT_TRUE(appInfo.contentHash.isEmpty());
    ASSERT_TRUE(savedContentHash(manager, filePath).isEmpty());

    // The next request
    ASSERT_TRUE(manager.loadContentHash(filePath, appInfo));
    ASSERT_EQ(appInfo.contentHash, sha256("1234"));
}

// Another file is put at the path, while the former one is hashed
TEST_F(AppInfoManagerTest, contentHashOfReplacedFile)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    constexpr int timeoutMsecs = 5000;

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QDir dir(tempDir.path());
    ASSERT_TRUE(dir.mkdir("old"));
    ASSERT_TRUE(dir.mkdir("new"));
    ASSERT_TRUE(FileUtil::writeFile(dir.filePath("old/app.exe"), "test"));
    ASSERT_TRUE(FileUtil::writeFile(dir.filePath("new/app.exe"), "1234"));

    // The file isn't touched by its path's change
    const QString linkPath = FileUtil::toNativeSeparators(dir.filePath("link"));
    const auto linkTo = [&](const QString &name) {
        const QString targetPath = FileUtil::toNativeSeparators(dir.filePath(name));

        QDir().rmdir(linkPath);

        return QProcess::execute("cmd.exe", { "/c", "mklink", "/J", linkPath, targetPath }) == 0;
    };

    ASSERT_TRUE(linkTo("old"));

    const QString filePath = linkPath + "\\app.exe";

    AppInfoManager manager(":memory:");
    manager.setUp();

    AppInfo appInfo;
    ASSERT_TRUE(manager.loadAppInfo(filePath, appInfo, /*withSign=*/false));

    FileOpenLock lock(filePath);
    ASSERT_TRUE(lock.isLocked());

    std::thread thread([&] { manager.loadContentHash(filePath, appInfo); });

    const bool isOpening = lock.waitOpening(timeoutMsecs);
    const bool isReplaced = linkTo("new");

    lock.close();
    thread.join();

    ASSERT_TRUE(isOpening);
    ASSERT_TRUE(isReplaced);

    ASSERT_TRUE(appInfo.contentHash.isEmpty());
    ASSERT_TRUE(savedContentHash(manager, filePath).isEmpty());

    // The next request
    ASSERT_TRUE(manager.loadContentHash(filePath, appInfo));
    ASSERT_EQ(appInfo.contentHash, sha256("1234"));
}

// The lookup always answers, with the empty hash too
TEST_F(AppInfoManagerTest, lookupContentHash)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    constexpr int timeoutMsecs = 5000;

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString filePath = tempDir.filePath("app.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    AppInfoManager manager(":memory:");
    manager.setUp();

    QSemaphore finished;
    QStringList infoPaths;
    QString hashPath;
    QByteArray contentHash;

    QObject::connect(
            &manager, &AppInfoManager::lookupInfoFinished, &manager,
            [&](const QString &appPath) { infoPaths.append(appPath); }, Qt::DirectConnection);
    QObject::connect(
            &manager, &AppInfoManager::lookupContentHashFinished, &manager,
            [&](const QString &appPath, const QByteArray &hash) {
                hashPath = appPath;
                contentHash = hash;
                finished.release();
            },
            Qt::DirectConnection);

    const auto lookup = [&](const QString &appPath) {
        manager.lookupContentHash(appPath);

        return finished.tryAcquire(1, timeoutMsecs) && hashPath == appPath;
    };

    ASSERT_TRUE(lookup(filePath));
    ASSERT_EQ(contentHash, sha256("test"));
    // The info was read by the lookup
    ASSERT_EQ(infoPaths, QStringList(filePath));

    ASSERT_TRUE(lookup(filePath));
    ASSERT_EQ(contentHash, sha256("test"));
    ASSERT_EQ(infoPaths.size(), 1);

    const HANDLE hFile = CreateFileW((LPCWSTR) filePath.utf16(), GENERIC_READ, /*share=*/0, nullptr,
            OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(hFile, INVALID_HANDLE_VALUE);

    DbQuery(manager.sqliteDb()).sql("UPDATE app SET content_hash = NULL;").executeOk();
    const bool isLockedDone = lookup(filePath);

    CloseHandle(hFile);

    ASSERT_TRUE(isLockedDone);
    ASSERT_TRUE(contentHash.isEmpty());

    ASSERT_TRUE(lookup("System"));
    ASSERT_TRUE(contentHash.isEmpty());
}
