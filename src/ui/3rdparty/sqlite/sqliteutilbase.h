#ifndef SQLITEUTILBASE_H
#define SQLITEUTILBASE_H

#include <QVariant>

#include <sqlite/sqlite_types.h>

class SqliteUtilBase
{
public:
    virtual SqliteDb *sqliteDb() const = 0;

    void removeDbFiles() const;
    void removeDbFilesToCleanOpen() const;

    /* The temporary DB's data doesn't survive the restart: no waits for the disk writes, the
     * files are kept in the OS cache. Call it after the WAL's and SHM's files are created. */
    void setDbTemporary(bool temporary = true) const;

    QString backupDbFilePath(const QString &path) const;
    bool backupDbFile(const QString &path) const;

protected:
    bool beginWriteTransaction();
    bool commitTransaction(); // rolls back on an error
    void endTransaction(bool &ok);

    bool executeWrite(const char *sql, const QVariantList &vars);
};

#endif // SQLITEUTILBASE_H
