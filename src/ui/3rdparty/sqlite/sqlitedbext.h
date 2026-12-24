#ifndef SQLITEDBEXT_H
#define SQLITEDBEXT_H

#include <QObject>
#include <QVector>

class SqliteDb;

class SqliteDbExt
{
public:
    static void registerExtensions(SqliteDb *sqliteDb);

    // The SQL function gives the id's place in the list, NULL for another id
    static bool setIdOrderFunction(
            SqliteDb *sqliteDb, const char *name, const QVector<qint64> &sortedIds);
};

#endif // SQLITEDBEXT_H
