#ifndef SQLITEDB_H
#define SQLITEDB_H

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariant>

#include <util/classhelpers.h>

#include "sqlitestmt.h"

QT_FORWARD_DECLARE_CLASS(QDir)

struct sqlite3;

class SqliteDb;
class SqliteStmt;

using SQLITEDB_ERRORLOG_FUNC = void (*)(void *context, int errCode, const char *message);
using SQLITEDB_MIGRATE_FUNC = bool (*)(SqliteDb *db, int version, bool isNewDb, void *context);

class SqliteDb
{
public:
    enum OpenFlag {
        OpenReadOnly = 0x00000001, // SQLITE_OPEN_READONLY
        OpenReadWrite = 0x00000002, // SQLITE_OPEN_READWRITE
        OpenCreate = 0x00000004, // SQLITE_OPEN_CREATE
        OpenUri = 0x00000040, // SQLITE_OPEN_URI
        OpenMemory = 0x00000080, // SQLITE_OPEN_MEMORY
        OpenNoMutex = 0x00008000, // SQLITE_OPEN_NOMUTEX
        OpenFullMutex = 0x00010000, // SQLITE_OPEN_FULLMUTEX
        OpenSharedCache = 0x00020000, // SQLITE_OPEN_SHAREDCACHE
        OpenPrivateCache = 0x00040000, // SQLITE_OPEN_PRIVATECACHE
        OpenNoFollow = 0x01000000, // SQLITE_OPEN_NOFOLLOW
        OpenDefaultReadOnly = (OpenReadOnly | OpenNoMutex),
        OpenDefaultReadWrite = (OpenReadWrite | OpenCreate | OpenNoMutex)
    };

    enum SyncMode {
        SyncOff = 0, // OFF
        SyncNormal, // NORMAL
        SyncFull, // FULL
        SyncExtra, // EXTRA
    };

    enum OptimizeFlag {
        OptimizeDefault = 0,
        OptimizeDebug = 0x00001, // Debugging mode.
        OptimizeAnalyze = 0x00002, // Run ANALYZE on tables that might benefit.
        OptimizeAnalysisLimit = 0x00010, // Temporary analysis_limit to prevent excess run-time.
        OptimizeCheckTablesSize = 0x10000, // Check the size of all tables.
        // On a long-lived connection's open
        OptimizeOnOpen = (OptimizeAnalyze | OptimizeAnalysisLimit | OptimizeCheckTablesSize),
    };
    Q_DECLARE_FLAGS(OptimizeFlags, OptimizeFlag)

    struct FtsTable
    {
        const QString contentTable;
        const QString contentRowid;
        const QStringList columns;
    };

    struct MigrateOptions
    {
        const char *sqlDir = nullptr;
        const char *sqlPragmas = nullptr;

        int version = 0;
        int userVersion = 0;

        bool recreate = true;
        bool importOldData = true;
        bool autoCopyTables = true;
        bool isRetry = false; // of the migration unfinished by the previous start

        QString backupFilePath;

        SQLITEDB_MIGRATE_FUNC migrateFunc = nullptr;
        void *migrateContext = nullptr;

        QVector<FtsTable> ftsTables;
    };

    explicit SqliteDb(
            const QString &filePath = QString(), quint32 openFlags = OpenDefaultReadWrite);
    virtual ~SqliteDb();

    struct sqlite3 *db() const { return m_db; }

    quint32 openFlags() const { return m_openFlags; }
    void setOpenFlags(quint32 v) { m_openFlags = v; }

    bool isReadOnly() const { return (m_openFlags & OpenReadOnly) != 0; }

    QString filePath() const { return m_filePath; }
    void setFilePath(const QString &v) { m_filePath = v; }

    // Opened, and migrated by openAndMigrate()
    bool isOpened() const { return m_isOpened; }

    bool open();
    void close();

    bool attach(const QString &schemaName, const QString &filePath = {});
    bool detach(const QString &schemaName);

    bool vacuum();
    bool vacuumInto(const QString &filePath);

    bool shrinkMemory();

    bool optimize(OptimizeFlags flags = OptimizeDefault);

    bool execute(const char *sql);
    bool executeStr(const QString &sql);

    bool done(SqliteStmt *stmt);

    qint64 lastInsertRowid() const;
    int changes() const;

    bool beginTransaction();
    bool beginWriteTransaction();
    bool endTransaction(bool ok = true);
    bool commitTransaction();
    bool rollbackTransaction();

    bool isAutoCommit() const;

    // After SQLITE_PROTOCOL (the WAL's read lock can't be taken: SQLite retries for ~10 s first)
    // the statements fail at once for a minute, so as not to block the thread again
    bool isProtocolBlocked() const;

    // Blocks the DB on SQLITE_PROTOCOL of a statement's preparing, execution or step
    void checkProtocolError(int resCode);

    int errorCode() const;
    QString errorMessage() const;

    int userVersion();
    bool setUserVersion(int v);

    // The DB's pages aren't damaged
    bool quickCheck();

    // Of a closed DB's file, 0 if it can't be read or, on checkPages, is damaged
    static int fileUserVersion(const QString &filePath, bool checkPages = false);

    QString encoding();
    bool setEncoding(const QString &v);

    SqliteDb::SyncMode synchronous();
    bool setSynchronous(SqliteDb::SyncMode syncMode);

    bool setBusyTimeoutMs(int v);

    static QString getFtsTableName(const QString &tableName);

    static QString migrationOldSchemaName();
    static QString migrationNewSchemaName();
    static QString entityName(const QString &schemaName, const QString &objectName);
    QStringList tableNames(const QString &schemaName = {});
    QStringList columnNames(const QString &tableName, const QString &schemaName = {});

    bool import(SqliteDb::MigrateOptions &opt);

    bool migrate(SqliteDb::MigrateOptions &opt);

    // Opens the file and migrates it, the errors are logged
    bool openAndMigrate(SqliteDb::MigrateOptions &opt);

    SqliteStmt *stmt(const char *sql);

    static bool isIoError(int errCode);
    static bool isDebugError(int errCode);

    static bool setErrorLogCallback(SQLITEDB_ERRORLOG_FUNC errorLogFunc, void *context = nullptr);

    /* Of the DBs opened after it: the last connection's close leaves the emptied WAL's and the
     * SHM's files. Without them a read-only connection creates them, or fails to open the DB if
     * it may not. */
    static void setWalPersistent(bool v);

private:
    bool canMigrate(const MigrateOptions &opt) const;
    bool isMigrationUnfinished(const MigrateOptions &opt);
    bool migrateDb(const MigrateOptions &opt, int userVersion, bool isNewDb);
    bool migrateSchema(const MigrateOptions &opt, int userVersion, bool isNewDb);
    bool migrateSqlScripts(const MigrateOptions &opt, int userVersion, bool isNewDb);
    bool migrateSqlScript(const QDir &sqlDir, int userVersion);

    bool migrateDbBegin(const MigrateOptions &opt, int &userVersion, bool &isNewDb);
    bool migrateDbEnd(const MigrateOptions &opt);

    bool createFtsTables(const MigrateOptions &opt);
    bool createFtsTable(const FtsTable &ftsTable);

    bool clearWithBackup(const MigrateOptions &opt);
    bool restoreBackup(const MigrateOptions &opt);
    bool importBackup(const MigrateOptions &opt);

    QString backupFilePath() const;

    bool importDb(const MigrateOptions &opt);
    bool copyTables(const QString &srcSchema, const QString &dstSchema);
    bool copyTable(const QString &srcSchema, const QString &dstSchema, const QString &tableName);
    bool clearTable(const QString &dstSchema, const QString &tableName);

    void setupPersistentWal();
    void truncatePersistentWal();

    // Writes the committed data to the disk: a commit itself doesn't wait for it (SyncNormal)
    bool flushWal();

    bool execAlways(const char *sql);

    void blockOnProtocolError();

    void clearStmts();

private:
    bool m_isOpened = false;

    quint32 m_openFlags = 0;
    sqlite3 *m_db = nullptr;
    qint64 m_protocolBlockDeadline = 0; // QDeadlineTimer's msecs, 0 - not blocked
    QString m_filePath;

    SqliteStmt m_blockedStmt; // unprepared, returned while the DB is blocked

    QHash<const char *, SqliteStmt *> m_stmts;
};

#endif // SQLITEDB_H
