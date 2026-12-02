#include "sqliteutilbase.h"

#include <QLoggingCategory>

#include <util/fileutil.h>
#include <util/osutil.h>

#include "dbquery.h"
#include "sqlitedb.h"

namespace {

const QLoggingCategory LC("db");

}

void SqliteUtilBase::removeDbFilesToCleanOpen() const
{
    const auto filePath = sqliteDb()->filePath();

    if (!FileUtil::fileExists(filePath + "-wal"))
        return;

    FileUtil::removeFilesByPrefix(filePath);
}

void SqliteUtilBase::setDbTemporary(bool temporary) const
{
    sqliteDb()->setSynchronous(temporary ? SqliteDb::SyncOff : SqliteDb::SyncNormal);

    const auto filePath = sqliteDb()->filePath();

    if (!FileUtil::setFilesTemporaryByPrefix(filePath, temporary)) {
        qCWarning(LC) << "Set temporary files error:" << filePath << OsUtil::errorMessage();
    }
}

bool SqliteUtilBase::backupDbFile(const QString &path) const
{
    const QString fileName = FileUtil::fileName(sqliteDb()->filePath());
    const QString destFilePath = path + fileName;

    FileUtil::removeFile(destFilePath);

    return sqliteDb()->vacuumInto(destFilePath);
}

bool SqliteUtilBase::beginWriteTransaction()
{
    return sqliteDb()->beginWriteTransaction();
}

void SqliteUtilBase::commitTransaction()
{
    sqliteDb()->commitTransaction();
}

void SqliteUtilBase::endTransaction(bool &ok)
{
    sqliteDb()->endTransaction(ok);
}

bool SqliteUtilBase::executeWrite(const char *sql, const QVariantList &vars)
{
    bool ok = false;

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok).sql(sql).vars(vars).executeOk();

    endTransaction(ok);

    return ok;
}
