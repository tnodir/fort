#include "appinfomanager.h"

#include <QImage>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <util/fileutil.h>
#include <virustotal/virustotalcache.h>

#include "apphashjob.h"
#include "appiconjob.h"
#include "appinfojob.h"
#include "appinfoutil.h"
#include "appinfoworker.h"

namespace {

inline constexpr int DATABASE_USER_VERSION = 11;

inline constexpr int APP_CACHE_MAX_COUNT = 3000;
inline constexpr int APP_PURGE_INTERVAL = 3000; // 3 seconds

const char *const sqlSelectAppInfo =
        "SELECT alt_path, file_descr, company_name, product_name, product_ver,"
        "    sign_status, sign_check_time, signer, signer_name, signer_subject, signer_root,"
        "    file_hash, content_hash,"
        "    vt_status, vt_malicious_count, vt_suspicious_count, vt_total_count,"
        "    vt_analysis_time, vt_check_time,"
        "    file_mod_time, file_size, file_volume, file_id, file_usn, icon_id"
        "  FROM app WHERE path = ?1;";

const char *const sqlSelectIconImage = "SELECT image FROM icon WHERE icon_id = ?1;";

const char *const sqlSelectIconIdByHash = "SELECT icon_id FROM icon WHERE hash = ?1;";

const char *const sqlInsertIcon = "INSERT INTO icon(ref_count, hash, image)"
                                  "  VALUES(1, ?1, ?2);";

const char *const sqlUpdateIconRefCount = "UPDATE icon"
                                          "  SET ref_count = ref_count + ?2"
                                          "  WHERE icon_id = ?1;";

const char *const sqlInsertAppInfo =
        "INSERT INTO app(path, alt_path, file_descr, company_name, product_name, product_ver,"
        "    sign_status, sign_check_time, signer, signer_name, signer_subject, signer_root,"
        "    file_hash, content_hash, file_mod_time, file_size, file_volume, file_id, file_usn,"
        "    icon_id)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17,"
        "    ?18, ?19, ?20);";

const char *const sqlUpdateSignInfo =
        "UPDATE app"
        "  SET sign_status = ?2, sign_check_time = ?3, signer = ?4, signer_name = ?5,"
        "    signer_subject = ?6, signer_root = ?7, file_hash = ?8"
        "  WHERE path = ?1;";

// Only of the hashed content: the path's info may be read again meanwhile
const char *const sqlUpdateContentHash =
        "UPDATE app"
        "  SET content_hash = ?2"
        "  WHERE path = ?1 AND file_volume = ?3 AND file_id = ?4 AND file_usn = ?5;";

// The same check's report is kept already
const char *const sqlUpdateVirusTotalReport =
        "UPDATE app"
        "  SET vt_status = ?3, vt_malicious_count = ?4, vt_suspicious_count = ?5,"
        "    vt_total_count = ?6, vt_analysis_time = ?7, vt_check_time = ?8"
        "  WHERE path = ?1 AND content_hash = ?2 AND vt_check_time IS NOT ?8;";

void fillAppInfo(const SqliteStmt &stmt, AppInfo &appInfo)
{
    appInfo.altPath = stmt.columnText(0);
    appInfo.fileDescription = stmt.columnText(1);
    appInfo.companyName = stmt.columnText(2);
    appInfo.productName = stmt.columnText(3);
    appInfo.productVersion = stmt.columnText(4);
    appInfo.signStatus = AppInfo::SignStatus(stmt.columnInt(5));
    appInfo.signCheckTime = stmt.columnDateTime(6);
    appInfo.signer = stmt.columnText(7);
    appInfo.signerName = stmt.columnText(8);
    appInfo.signerSubject = stmt.columnText(9);
    appInfo.signerRoot = stmt.columnBlob(10);
    appInfo.fileHash = stmt.columnBlob(11);
    appInfo.contentHash = stmt.columnBlob(12);
    VirusTotalCache::fillReport(stmt, appInfo.virusTotalReport, /*column=*/13);
    appInfo.fileModTime = stmt.columnDateTime(19);
    appInfo.fileKey.size = stmt.columnInt64(20);
    appInfo.fileKey.volumeSerial = quint32(stmt.columnInt64(21));
    appInfo.fileKey.fileId = quint64(stmt.columnInt64(22));
    appInfo.fileKey.usn = stmt.columnInt64(23);
    appInfo.iconId = stmt.columnInt64(24);
}

const char *const sqlSelectAppCount = "SELECT count(*) FROM app;";

const char *const sqlSelectOldApps = "SELECT path, icon_id"
                                     "  FROM app"
                                     "  ORDER BY app_id"
                                     "  LIMIT ?1;";

const char *const sqlDeleteIconIfNotUsed = "DELETE FROM icon"
                                           "  WHERE icon_id = ?1 AND ref_count = 0;";

const char *const sqlDeleteApp = "DELETE FROM app WHERE path = ?1;";

// The urgent lookups don't wait for the other ones, e.g. of a big file
class AppInfoUrgentManager : public WorkerManager
{
public:
    AppInfoUrgentManager() { setMaxWorkersCount(1); }

protected:
    WorkerObject *createWorker() override { return new AppInfoWorker(this); }
};

}

AppInfoManager::AppInfoManager(const QString &filePath, QObject *parent, quint32 openFlags) :
    WorkerManager(parent),
    m_appsPurgeTimer(APP_PURGE_INTERVAL),
    m_sqliteDb(new SqliteDb(filePath, openFlags)),
    m_urgentManager(new AppInfoUrgentManager())
{
    setMaxWorkersCount(1);

    connect(&m_appsPurgeTimer, &QTimer::timeout, this, &AppInfoManager::purgeApps);
}

// The running jobs use the DB and the mutex
AppInfoManager::~AppInfoManager()
{
    m_urgentManager->abortWorkers();
    abortWorkers();
}

void AppInfoManager::setUp()
{
    setupDb();
}

WorkerObject *AppInfoManager::createWorker()
{
    return new AppInfoWorker(this);
}

bool AppInfoManager::lookupAppInfo(const QString &appPath, bool withSign)
{
    enqueueJob(WorkerJobPtr(new AppInfoJob(this, appPath, withSign)));

    return true;
}

// The master's lookup for a file check: beside the clients' ones
void AppInfoManager::lookupAppInfoUrgent(const QString &appPath)
{
    m_urgentManager->enqueueJob(
            WorkerJobPtr(new AppInfoJob(this, appPath, /*withSign=*/true, /*urgent=*/true)));
}

bool AppInfoManager::lookupContentHash(const QString &appPath, QString * /*errorText*/)
{
    enqueueJob(WorkerJobPtr(new AppHashJob(appPath)));

    return true;
}

void AppInfoManager::lookupAppIcon(const QString &appPath, qint64 iconId)
{
    enqueueJob(WorkerJobPtr(new AppIconJob(appPath, iconId)));
}

void AppInfoManager::checkLookupInfoFinished(const QString &appPath, bool withSign)
{
    // The unread file has no info in the DB: its lookup is finished too
    AppInfo appInfo;
    loadInfoFromDb(appPath, appInfo);

    emit lookupInfoFinished(appPath, appInfo, withSign);
}

// Another worker's lookup of the path ends first: its info is then loaded from the DB
bool AppInfoManager::loadAppInfo(const QString &appPath, AppInfo &appInfo, bool withSign)
{
    lockPath(appPath);

    const bool infoChanged = loadPathInfo(appPath, appInfo, withSign);

    unlockPath(appPath);

    return infoChanged;
}

bool AppInfoManager::loadContentHash(const QString &appPath, AppInfo &appInfo)
{
    if (FileUtil::isSystemApp(appPath))
        return false;

    const bool infoChanged = loadAppInfo(appPath, appInfo, /*withSign=*/false);

    updateContentHash(appPath, appInfo);

    return infoChanged;
}

bool AppInfoManager::loadInfoFromFs(const QString &appPath, AppInfo &appInfo, bool withSign)
{
    if (!appInfo.fileExists)
        return false;

    return AppInfoUtil::getInfo(appPath, appInfo, withSign);
}

QImage AppInfoManager::loadIconFromFs(const QString &appPath, const AppInfo &appInfo)
{
    return AppInfoUtil::getIcon(appInfo.filePath(appPath));
}

void AppInfoManager::lockPath(const QString &appPath)
{
    QMutexLocker locker(&m_mutex);

    while (m_lockedPaths.contains(appPath)) {
        m_pathUnlocked.wait(&m_mutex);
    }

    m_lockedPaths.insert(appPath);
}

void AppInfoManager::unlockPath(const QString &appPath)
{
    QMutexLocker locker(&m_mutex);

    m_lockedPaths.remove(appPath);

    m_pathUnlocked.wakeAll();
}

bool AppInfoManager::loadPathInfo(const QString &appPath, AppInfo &appInfo, bool withSign)
{
    // Try to load from DB
    if (loadPathInfoFromDb(appPath, appInfo)) {
        const auto oldSignStatus = appInfo.signStatus;

        if (!withSign || updateSignInfo(appPath, appInfo)) {
            return appInfo.signStatus != oldSignStatus;
        }

        deleteAppInfo(appPath, appInfo);
    }

    appInfo = AppInfo();

    // Try to load from FS
    if (loadInfoFromFs(appPath, appInfo, withSign)) {
        const QImage appIcon = loadIconFromFs(appPath, appInfo);

        saveToDb(appPath, appInfo, appIcon);
    }

    return true;
}

bool AppInfoManager::loadPathInfoFromDb(const QString &appPath, AppInfo &appInfo)
{
    if (!loadInfoFromDb(appPath, appInfo))
        return false;

    // Was the file modified?
    if (appInfo.checkFileChanged(appPath)) {
        deleteAppInfo(appPath, appInfo);
        return false;
    }

    return true;
}

// Verifies the unchanged file's outdated signature again: its other info and icon stay.
// Returns false, when the file's info must be read again: its signature isn't verified yet
bool AppInfoManager::updateSignInfo(const QString &appPath, AppInfo &appInfo)
{
    if (!appInfo.fileExists || FileUtil::isSystemApp(appPath))
        return true;

    if (!appInfo.isSignOutdated())
        return true;

    AppInfo newInfo = appInfo;

    // The file isn't read or is changed meanwhile: the next lookup reads the verified one
    if (!AppInfoUtil::signInfo(appInfo.filePath(appPath), newInfo)
            || !newInfo.fileKey.isSameContent(appInfo.fileKey)) {
        return appInfo.isSignChecked();
    }

    // The same content's hash isn't lost by a failed check
    if (newInfo.fileHash.isEmpty()) {
        newInfo.fileHash = appInfo.fileHash;
    }

    appInfo = newInfo;
    saveSignInfo(appPath, appInfo);

    return true;
}

void AppInfoManager::updateContentHash(const QString &appPath, AppInfo &appInfo)
{
    // It's saved for a file with USN only: another one may be written with its key unchanged
    if (!appInfo.contentHash.isEmpty() && appInfo.fileExists)
        return;

    AppFileKey fileKey;
    const QByteArray contentHash = AppInfoUtil::contentHash(appInfo.filePath(appPath), fileKey);

    // The hash is of the info's content and the path's file isn't changed or deleted meanwhile
    const bool isUnchanged =
            fileKey.isSameContent(appInfo.fileKey) && !appInfo.checkFileChanged(appPath);

    appInfo.contentHash = (isUnchanged && appInfo.fileExists) ? contentHash : QByteArray();

    if (fileKey.hasUsn() && !appInfo.contentHash.isEmpty()) {
        saveContentHash(appPath, appInfo);
    }
}

bool AppInfoManager::loadInfoFromDb(const QString &appPath, AppInfo &appInfo)
{
    if (appPath.isEmpty())
        return false;

    QMutexLocker locker(&m_mutex);

    // Load version info
    SqliteStmt stmt;
    if (!stmt.prepare(sqliteDb(), sqlSelectAppInfo))
        return false;

    stmt.bindText(1, appPath);

    if (stmt.step() != SqliteStmt::StepRow)
        return false;

    fillAppInfo(stmt, appInfo);

    return true;
}

bool AppInfoManager::loadFreshInfoFromDb(const QString &appPath, AppInfo &appInfo)
{
    if (!loadInfoFromDb(appPath, appInfo))
        return false;

    // A deleted file's info is stale too
    return !appInfo.checkFileChanged(appPath) && appInfo.fileExists;
}

bool AppInfoManager::setupDb()
{
    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/appinfo/migrations",
        .version = DATABASE_USER_VERSION,
        .recreate = true,
        .importOldData = false,
    };

    return sqliteDb()->openAndMigrate(opt);
}

void AppInfoManager::saveAppIcon(const QImage &appIcon, QVariant &iconId, bool &ok)
{
    const uint iconHash = uint(qHashBits(appIcon.constBits(), size_t(appIcon.sizeInBytes())));

    iconId = DbQuery(sqliteDb()).sql(sqlSelectIconIdByHash).vars({ iconHash }).execute();
    if (iconId.isNull()) {
        DbQuery(sqliteDb(), &ok).sql(sqlInsertIcon).vars({ iconHash, appIcon }).executeOk();
        if (ok) {
            iconId = sqliteDb()->lastInsertRowid();
        }
    } else {
        DbQuery(sqliteDb(), &ok)
                .sql(sqlUpdateIconRefCount)
                .vars({ iconId, /*ref_count=*/+1 })
                .executeOk();
    }
}

void AppInfoManager::saveAppInfo(
        const QString &appPath, const AppInfo &appInfo, const QVariant &iconId, bool &ok)
{
    const QVariantList vars = {
        appPath,
        appInfo.altPath,
        appInfo.fileDescription,
        appInfo.companyName,
        appInfo.productName,
        appInfo.productVersion,
        int(appInfo.signStatus),
        appInfo.signCheckTime,
        appInfo.signer,
        appInfo.signerName,
        appInfo.signerSubject,
        appInfo.signerRoot,
        appInfo.fileHash,
        appInfo.contentHash,
        appInfo.fileModTime,
        appInfo.fileKey.size,
        appInfo.fileKey.volumeSerial,
        qint64(appInfo.fileKey.fileId),
        appInfo.fileKey.usn,
        iconId,
    };

    DbQuery(sqliteDb(), &ok).sql(sqlInsertAppInfo).vars(vars).executeOk();
}

void AppInfoManager::saveSignInfo(const QString &appPath, const AppInfo &appInfo)
{
    const QVariantList vars = {
        appPath,
        int(appInfo.signStatus),
        appInfo.signCheckTime,
        appInfo.signer,
        appInfo.signerName,
        appInfo.signerSubject,
        appInfo.signerRoot,
        appInfo.fileHash,
    };

    QMutexLocker locker(&m_mutex);

    DbQuery(sqliteDb()).sql(sqlUpdateSignInfo).vars(vars).executeOk();
}

void AppInfoManager::saveContentHash(const QString &appPath, const AppInfo &appInfo)
{
    const QVariantList vars = {
        appPath,
        appInfo.contentHash,
        appInfo.fileKey.volumeSerial,
        qint64(appInfo.fileKey.fileId),
        appInfo.fileKey.usn,
    };

    QMutexLocker locker(&m_mutex);

    DbQuery(sqliteDb()).sql(sqlUpdateContentHash).vars(vars).executeOk();
}

void AppInfoManager::saveVirusTotalReport(
        const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report)
{
    if (!report.isFileAnswer())
        return;

    if (updateVirusTotalReport(appPath, contentHash, report)) {
        checkLookupInfoFinished(appPath, /*withSign=*/false);
    }
}

bool AppInfoManager::updateVirusTotalReport(
        const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report)
{
    const QVariantList vars =
            QVariantList { appPath, contentHash } + VirusTotalCache::reportVars(report);

    QMutexLocker locker(&m_mutex);

    bool ok = false;
    DbQuery(sqliteDb(), &ok).sql(sqlUpdateVirusTotalReport).vars(vars).executeOk();

    return ok && sqliteDb()->changes() != 0;
}

void AppInfoManager::emitAppsPurge()
{
    QMetaObject::invokeMethod(&m_appsPurgeTimer, &TriggerTimer::startTrigger, Qt::QueuedConnection);
}

void AppInfoManager::purgeApps()
{
    QMutexLocker locker(&m_mutex);

    beginWriteTransaction();

    const int appCount = DbQuery(sqliteDb()).sql(sqlSelectAppCount).execute().toInt();
    const int excessCount = appCount - APP_CACHE_MAX_COUNT;

    if (excessCount > 0) {
        deleteOldApps(excessCount);
    }

    commitTransaction();
}

QImage AppInfoManager::loadIconFromDb(qint64 iconId)
{
    if (iconId == 0)
        return {};

    QMutexLocker locker(&m_mutex);

    const QVariant icon = DbQuery(sqliteDb()).sql(sqlSelectIconImage).vars({ iconId }).execute();

    return icon.value<QImage>();
}

bool AppInfoManager::saveToDb(const QString &appPath, AppInfo &appInfo, const QImage &appIcon)
{
    QMutexLocker locker(&m_mutex);

    bool ok = true;

    beginWriteTransaction();

    // Save icon image
    QVariant iconId;
    saveAppIcon(appIcon, iconId, ok);

    // Save version info
    if (ok) {
        saveAppInfo(appPath, appInfo, iconId, ok);
    }

    endTransaction(ok);

    if (ok) {
        appInfo.iconId = iconId.toLongLong();

        // Delete excess infos later
        emitAppsPurge();
    }

    return ok;
}

void AppInfoManager::deleteAppInfo(const QString &appPath, const AppInfo &appInfo)
{
    QStringList appPaths;
    QHash<qint64, int> iconIds;

    appPaths.append(appPath);

    if (appInfo.isValid()) {
        iconIds.insert(appInfo.iconId, 1);
    }

    // Delete app info & icon
    {
        QMutexLocker locker(&m_mutex);

        beginWriteTransaction();

        deleteAppsAndIcons(appPaths, iconIds);

        commitTransaction();
    }
}

void AppInfoManager::deleteOldApps(int limitCount)
{
    QStringList appPaths;
    QHash<qint64, int> iconIds;

    // Get old app info list
    getOldAppsAndIcons(appPaths, iconIds, limitCount);

    // Delete old app infos & icons
    if (!appPaths.isEmpty()) {
        deleteAppsAndIcons(appPaths, iconIds);
    }
}

void AppInfoManager::optimizeDb()
{
    QMutexLocker locker(&m_mutex);

    sqliteDb()->optimize();
}

void AppInfoManager::getOldAppsAndIcons(
        QStringList &appPaths, QHash<qint64, int> &iconIds, int limitCount) const
{
    SqliteStmt stmt;
    if (!stmt.prepare(sqliteDb(), sqlSelectOldApps, SqliteStmt::PreparePersistent))
        return;

    stmt.bindInt(1, limitCount);

    while (stmt.step() == SqliteStmt::StepRow) {
        const QString appPath = stmt.columnText(0);
        appPaths.append(appPath);

        const qint64 iconId = stmt.columnInt64(1);
        const int iconCount = iconIds.value(iconId) + 1;
        iconIds.insert(iconId, iconCount);
    }
}

void AppInfoManager::deleteAppsAndIcons(
        const QStringList &appPaths, const QHash<qint64, int> &iconIds)
{
    bool ok = false;

    // Delete old icons
    deleteIcons(iconIds, ok);

    // Delete old app infos
    if (ok) {
        deleteApps(appPaths, ok);
    }
}

void AppInfoManager::deleteIcons(const QHash<qint64, int> &iconIds, bool &ok)
{
    auto iconIt = iconIds.constBegin();
    for (; iconIt != iconIds.constEnd(); ++iconIt) {
        const qint64 iconId = iconIt.key();
        const int deleteCount = iconIt.value();

        deleteIcon(iconId, deleteCount, ok);
        if (!ok)
            break;
    }
}

void AppInfoManager::deleteIcon(qint64 iconId, int deleteCount, bool &ok)
{
    DbQuery(sqliteDb(), &ok)
            .sql(sqlUpdateIconRefCount)
            .vars({ iconId, /*ref_count=*/-deleteCount })
            .executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteIconIfNotUsed).vars({ iconId }).executeOk();
    }
}

void AppInfoManager::deleteApps(const QStringList &appPaths, bool &ok)
{
    for (const QString &path : appPaths) {
        deleteApp(path, ok);
        if (!ok)
            break;
    }
}

void AppInfoManager::deleteApp(const QString &appPath, bool &ok)
{
    DbQuery(sqliteDb(), &ok).sql(sqlDeleteApp).vars({ appPath }).executeOk();
}
