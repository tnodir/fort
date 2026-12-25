#ifndef VIRUSTOTALCACHE_H
#define VIRUSTOTALCACHE_H

#include <QByteArray>

#include <sqlite/sqliteutilbase.h>

#include <util/classhelpers.h>

#include "virustotalreport.h"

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

private:
    SqliteDbPtr m_sqliteDb;
};

#endif // VIRUSTOTALCACHE_H
