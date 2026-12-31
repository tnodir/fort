#ifndef VIRUSTOTALCACHE_H
#define VIRUSTOTALCACHE_H

#include <QByteArray>
#include <QVariant>

#include <sqlite/sqliteutilbase.h>

#include <util/classhelpers.h>

#include "virustotalreport.h"

class SqliteStmt;

// The files' reports by their SHA-256, kept over the restarts to save the API key's quota
class VirusTotalCache : public SqliteUtilBase
{
public:
    explicit VirusTotalCache(const QString &filePath);
    CLASS_DELETE_COPY_MOVE(VirusTotalCache)

    SqliteDb *sqliteDb() const override { return m_sqliteDb.data(); }

    bool setUp();

    // Returns false, when there is no report valid at the time
    bool loadReport(const QByteArray &contentHash, qint64 unixTime, VirusTotalReport &report) const;

    // Only an answer about the file is saved: an error doesn't replace it.
    // Deletes the reports outdated by the saved one's check time
    bool saveReport(const QByteArray &contentHash, const VirusTotalReport &report);

    // The kept columns: the status, the counts and the times
    static QVariantList reportVars(const VirusTotalReport &report);
    static void fillReport(const SqliteStmt &stmt, VirusTotalReport &report, int column = 0);

private:
    SqliteDbPtr m_sqliteDb;
};

#endif // VIRUSTOTALCACHE_H
