#include "virustotalcache.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

namespace {

inline constexpr int DATABASE_USER_VERSION = 1;

const char *const sqlSelectReport =
        "SELECT status, malicious_count, suspicious_count, total_count, analysis_time, check_time"
        "  FROM report"
        "  WHERE content_hash = ?1 AND check_time <= ?2 AND expire_time > ?2;";

const char *const sqlUpsertReport =
        "INSERT OR REPLACE INTO report(content_hash, status,"
        "    malicious_count, suspicious_count, total_count, analysis_time, check_time,"
        "    expire_time)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);";

// A check's time is in the future, when the clock was set back
const char *const sqlDeleteOutdatedReports =
        "DELETE FROM report WHERE check_time > ?1 OR expire_time <= ?1;";

}

VirusTotalCache::VirusTotalCache(const QString &filePath) : m_sqliteDb(new SqliteDb(filePath)) { }

bool VirusTotalCache::setUp()
{
    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/virustotal/migrations",
        .version = DATABASE_USER_VERSION,
        .recreate = true,
        .importOldData = false,
    };

    return sqliteDb()->openAndMigrate(opt);
}

bool VirusTotalCache::loadReport(
        const QByteArray &contentHash, qint64 unixTime, VirusTotalReport &report) const
{
    SqliteStmt stmt;
    DbQuery query(sqliteDb());

    if (!query.sql(sqlSelectReport).vars({ contentHash, unixTime }).prepareRow(stmt))
        return false;

    fillReport(stmt, report);

    return true;
}

bool VirusTotalCache::saveReport(const QByteArray &contentHash, const VirusTotalReport &report)
{
    const qint64 validSecs = report.validSecs();
    if (validSecs == 0)
        return false;

    const QVariantList vars = QVariantList { contentHash } + reportVars(report)
            << (report.checkTime + validSecs);

    bool ok = false;

    beginWriteTransaction();

    DbQuery(sqliteDb(), &ok).sql(sqlDeleteOutdatedReports).vars({ report.checkTime }).executeOk();

    if (ok) {
        DbQuery(sqliteDb(), &ok).sql(sqlUpsertReport).vars(vars).executeOk();
    }

    endTransaction(ok);

    return ok;
}

QVariantList VirusTotalCache::reportVars(const VirusTotalReport &report)
{
    return {
        int(report.status),
        report.maliciousCount,
        report.suspiciousCount,
        report.totalCount,
        report.analysisTime,
        report.checkTime,
    };
}

void VirusTotalCache::fillReport(const SqliteStmt &stmt, VirusTotalReport &report, int column)
{
    report.status = VirusTotalReport::Status(stmt.columnInt(column));
    report.maliciousCount = quint16(stmt.columnInt(column + 1));
    report.suspiciousCount = quint16(stmt.columnInt(column + 2));
    report.totalCount = quint16(stmt.columnInt(column + 3));
    report.analysisTime = stmt.columnInt64(column + 4);
    report.checkTime = stmt.columnInt64(column + 5);
}
