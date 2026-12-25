#include "sqliteutilbase.h"

#include <QLoggingCategory>

#include <util/fileutil.h>
#include <util/osutil.h>

#include "dbquery.h"
#include "sqlitedb.h"

namespace {

const QLoggingCategory LC("db");

}

void SqliteUtilBase::removeDbFiles() const
{
    FileUtil::removeFilesByPrefix(sqliteDb()->filePath());
}

void SqliteUtilBase::removeDbFilesToCleanOpen() const
{
    // An emptied WAL is left by a clean close (SqliteDb::setWalPersistent())
    if (FileUtil::fileSize(sqliteDb()->filePath() + "-wal") <= 0)
        return;

    removeDbFiles();
}

void SqliteUtilBase::setDbTemporary(bool temporary) const
{
    sqliteDb()->setSynchronous(temporary ? SqliteDb::SyncOff : SqliteDb::SyncNormal);

    const auto filePath = sqliteDb()->filePath();

    if (!FileUtil::setFilesTemporaryByPrefix(filePath, temporary)) {
        qCWarning(LC) << "Set temporary files error:" << filePath << OsUtil::errorMessage();
    }
}

QString SqliteUtilBase::backupDbFilePath(const QString &path) const
{
    return path + FileUtil::fileName(sqliteDb()->filePath());
}

bool SqliteUtilBase::backupDbFile(const QString &path) const
{
    const QString destFilePath = backupDbFilePath(path);

    FileUtil::removeFile(destFilePath);

    return sqliteDb()->vacuumInto(destFilePath);
}

bool SqliteUtilBase::beginWriteTransaction()
{
    return sqliteDb()->beginWriteTransaction();
}

bool SqliteUtilBase::commitTransaction()
{
    bool ok = true;
    endTransaction(ok);

    return ok;
}

void SqliteUtilBase::endTransaction(bool &ok)
{
    ok = sqliteDb()->endTransaction(ok);
}

bool SqliteUtilBase::executeWrite(const char *sql, const QVariantList &vars)
{
    bool ok = false;

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok).sql(sql).vars(vars).executeOk();

    endTransaction(ok);

    return ok;
}
