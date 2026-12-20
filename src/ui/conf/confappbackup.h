#ifndef CONFAPPBACKUP_H
#define CONFAPPBACKUP_H

#include <QString>

class SqliteDb;

class ConfAppBackup
{
public:
    // Imports the attached backup's Programs absent by their paths, with their publishers and
    // files' snapshots, and alerts them, and the publishers' trusts: in the caller's write
    // transaction
    static bool importApps(SqliteDb *sqliteDb, const QString &schemaName);
};

#endif // CONFAPPBACKUP_H
