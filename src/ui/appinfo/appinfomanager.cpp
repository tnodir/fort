#include "appinfomanager.h"

#include <QImage>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include "appiconjob.h"
#include "appinfojob.h"
#include "appinfoutil.h"
#include "appinfoworker.h"

namespace {

inline constexpr int DATABASE_USER_VERSION = 9;

inline constexpr int APP_CACHE_MAX_COUNT = 3000;
inline constexpr int APP_PURGE_INTERVAL = 3000; // 3 seconds

const char *const sqlSelectAppInfo =
        "SELECT alt_path, file_descr, company_name, product_name, product_ver,"
        "    sign_status, signer, signer_name, signer_subject, signer_root, file_hash,"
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
        "    sign_status, signer, signer_name, signer_subject, signer_root, file_hash,"
        "    file_mod_time, file_size, file_volume, file_id, file_usn, icon_id)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17,"
        "    ?18);";

void fillAppInfo(const SqliteStmt &stmt, AppInfo &appInfo)
{
    appInfo.altPath = stmt.columnText(0);
    appInfo.fileDescription = stmt.columnText(1);
    appInfo.companyName = stmt.columnText(2);
    appInfo.productName = stmt.columnText(3);
    appInfo.productVersion = stmt.columnText(4);
    appInfo.signStatus = AppInfo::SignStatus(stmt.columnInt(5));
    appInfo.signer = stmt.columnText(6);
    appInfo.signerName = stmt.columnText(7);
    appInfo.signerSubject = stmt.columnText(8);
    appInfo.signerRoot = stmt.columnBlob(9);
    appInfo.fileHash = stmt.columnBlob(10);
    appInfo.fileModTime = stmt.columnDateTime(11);
    appInfo.fileKey.size = stmt.columnInt64(12);
    appInfo.fileKey.volumeSerial = quint32(stmt.columnInt64(13));
    appInfo.fileKey.fileId = quint64(stmt.columnInt64(14));
    appInfo.fileKey.usn = stmt.columnInt64(15);
    appInfo.iconId = stmt.columnInt64(16);
}

const char *const sqlSelectAppCount = "SELECT count(*) FROM app;";

const char *const sqlSelectOldApps = "SELECT path, icon_id"
                                     "  FROM app"
                                     "  ORDER BY app_id"
                                     "  LIMIT ?1;";

const char *const sqlDeleteIconIfNotUsed = "DELETE FROM icon"
                                           "  WHERE icon_id = ?1 AND ref_count = 0;";

const char *const sqlDeleteApp = "DELETE FROM app WHERE path = ?1;";

}

AppInfoManager::AppInfoManager(const QString &filePath, QObject *parent, quint32 openFlags) :
    WorkerManager(parent),
    m_appsPurgeTimer(APP_PURGE_INTERVAL),
    m_sqliteDb(new SqliteDb(filePath, openFlags))
{
    setMaxWorkersCount(1);

    connect(&m_appsPurgeTimer, &QTimer::timeout, this, &AppInfoManager::purgeApps);
}

void AppInfoManager::setUp()
{
    setupDb();
}

WorkerObject *AppInfoManager::createWorker()
{
    return new AppInfoWorker(this);
}

void AppInfoManager::lookupAppInfo(const QString &appPath)
{
    enqueueJob(WorkerJobPtr(new AppInfoJob(appPath)));
}

// The master's lookup for a file check: before the clients' ones, the file without USN is read
void AppInfoManager::lookupAppInfoUrgent(const QString &appPath)
{
    enqueueUrgentJob(WorkerJobPtr(new AppInfoJob(appPath, /*urgent=*/true)));
}

void AppInfoManager::lookupAppIcon(const QString &appPath, qint64 iconId)
{
    enqueueJob(WorkerJobPtr(new AppIconJob(appPath, iconId)));
}

void AppInfoManager::checkLookupInfoFinished(const QString &appPath)
{
    AppInfo appInfo;
    if (loadInfoFromDb(appPath, appInfo)) {
        emit lookupInfoFinished(appPath, appInfo);
    }
}

void AppInfoManager::loadAppInfo(const QString &appPath, AppInfo &appInfo, bool trustModTime)
{
    // Try to load from DB
    bool loadedFromDb = loadInfoFromDb(appPath, appInfo);

    // Was the file modified?
    if (loadedFromDb && appInfo.checkFileChanged(appPath, trustModTime)) {
        loadedFromDb = false;
        deleteAppInfo(appPath, appInfo);
        appInfo = AppInfo();
    }

    // Try to load from FS
    if (!loadedFromDb && loadInfoFromFs(appPath, appInfo)) {
        const QImage appIcon = loadIconFromFs(appPath, appInfo);

        saveToDb(appPath, appInfo, appIcon);
    }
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
        appInfo.signer,
        appInfo.signerName,
        appInfo.signerSubject,
        appInfo.signerRoot,
        appInfo.fileHash,
        appInfo.fileModTime,
        appInfo.fileKey.size,
        appInfo.fileKey.volumeSerial,
        qint64(appInfo.fileKey.fileId),
        appInfo.fileKey.usn,
        iconId,
    };

    DbQuery(sqliteDb(), &ok).sql(sqlInsertAppInfo).vars(vars).executeOk();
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
