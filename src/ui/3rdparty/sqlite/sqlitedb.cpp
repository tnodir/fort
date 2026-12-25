#include "sqlitedb.h"

#include <QAtomicInt>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QLoggingCategory>
#include <QSet>

#include <sqlite.h>

#include "dbquery.h"
#include "sqlitedbext.h"
#include "sqlitestmt.h"

namespace {

const QLoggingCategory LC("db");

inline constexpr int DATABASE_BUSY_TIMEOUT = 3000; // 3 seconds

inline constexpr int DATABASE_PROTOCOL_BLOCK_TIMEOUT = 60 * 1000; // 1 minute

const char *const defaultSqlPragmas = "PRAGMA journal_mode = WAL;"
                                      "PRAGMA locking_mode = NORMAL;"
                                      "PRAGMA synchronous = NORMAL;"
                                      "PRAGMA encoding = 'UTF-8';";

const QString ftsTableSuffix = "_fts";

QAtomicInt g_sqliteInitCount;

QAtomicInt g_isWalPersistent;

bool removeDbFile(const QString &filePath)
{
    if (filePath.startsWith(QLatin1Char(':')))
        return true; // can't remove from qrc

    if (QFile::exists(filePath) && !QFile::remove(filePath)) {
        qCCritical(LC) << "Cannot remove file:" << filePath;
        return false;
    }

    return true;
}

bool renameDbFile(const QString &filePath, const QString &newFilePath)
{
    removeDbFile(newFilePath);

    if (!QFile::rename(filePath, newFilePath)) {
        qCCritical(LC) << "Cannot rename file" << filePath << "to" << newFilePath;
        return false;
    }
    return true;
}

QString makeTriggerColumnNames(
        const QString &rowIdName, const QStringList &columnNames, const QString &prefix)
{
    return (prefix + rowIdName) + (',' + prefix) + columnNames.join(',' + prefix);
}

}

SqliteDb::SqliteDb(const QString &filePath, quint32 openFlags) :
    m_openFlags(openFlags != 0 ? openFlags : OpenDefaultReadWrite), m_filePath(filePath)
{
    if (g_sqliteInitCount++ == 0) {
        sqlite3_initialize();
    }
}

SqliteDb::~SqliteDb()
{
    close();

    if (--g_sqliteInitCount == 0) {
        sqlite3_shutdown();
    }
}

bool SqliteDb::open()
{
    const auto filePathUtf8 = m_filePath.toUtf8();

    const bool ok = sqlite3_open_v2(filePathUtf8.data(), &m_db, m_openFlags, nullptr) == SQLITE_OK;

    m_isOpened = ok;

    if (ok) {
        setBusyTimeoutMs(DATABASE_BUSY_TIMEOUT);
        setupPersistentWal();

        SqliteDbExt::registerExtensions(this);
    }

    return ok;
}

void SqliteDb::close()
{
    clearStmts();

    const bool wasOpened = m_isOpened;
    m_isOpened = false;

    if (m_db) {
        if (wasOpened) {
            truncatePersistentWal();
        }

        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

void SqliteDb::setupPersistentWal()
{
    if (!g_isWalPersistent)
        return;

    int on = 1;
    sqlite3_file_control(m_db, nullptr, SQLITE_FCNTL_PERSIST_WAL, &on);
}

void SqliteDb::truncatePersistentWal()
{
    if (!g_isWalPersistent)
        return;

    // Only on the close: with the limit each commit checks the file's size
    sqlite3_exec(m_db, "PRAGMA journal_size_limit = 0;", nullptr, nullptr, nullptr);
}

bool SqliteDb::flushWal()
{
    const int res = sqlite3_wal_checkpoint_v2(
            m_db, "main", SQLITE_CHECKPOINT_FULL, /*pnLog=*/nullptr, /*pnCkpt=*/nullptr);

    if (res != SQLITE_OK) {
        qCWarning(LC) << "WAL flush error:" << filePath() << errorMessage();
        return false;
    }

    return true;
}

bool SqliteDb::attach(const QString &schemaName, const QString &filePath)
{
    return DbQuery(this)
            .sql("ATTACH DATABASE ?1 AS ?2;")
            .vars({ filePath, schemaName })
            .executeOk();
}

bool SqliteDb::detach(const QString &schemaName)
{
    return DbQuery(this).sql("DETACH DATABASE ?1;").vars({ schemaName }).executeOk();
}

bool SqliteDb::vacuum()
{
    return execute("VACUUM;");
}

bool SqliteDb::vacuumInto(const QString &filePath)
{
    return DbQuery(this).sql("VACUUM INTO ?1;").vars({ filePath }).executeOk();
}

bool SqliteDb::shrinkMemory()
{
    return execute("PRAGMA shrink_memory;");
}

bool SqliteDb::optimize(OptimizeFlags flags)
{
    const bool ok = (flags == OptimizeDefault)
            ? execute("PRAGMA optimize;")
            : executeStr(QString("PRAGMA optimize(%1);").arg(int(flags)));

    if (!ok) {
        qCWarning(LC) << "Optimize error:" << filePath() << errorMessage();
    }

    return ok;
}

bool SqliteDb::execute(const char *sql)
{
    if (isProtocolBlocked())
        return false;

    return execAlways(sql);
}

bool SqliteDb::execAlways(const char *sql)
{
    const int res = sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr);

    checkProtocolError(res);

    return res == SQLITE_OK;
}

bool SqliteDb::isProtocolBlocked() const
{
    // Not blocked yet: without reading the clock
    if (m_protocolBlockDeadline == 0)
        return false;

    return QDeadlineTimer::current().deadline() < m_protocolBlockDeadline;
}

void SqliteDb::checkProtocolError(int resCode)
{
    if (resCode == SQLITE_PROTOCOL) {
        blockOnProtocolError();
    }
}

void SqliteDb::blockOnProtocolError()
{
    m_protocolBlockDeadline = QDeadlineTimer(DATABASE_PROTOCOL_BLOCK_TIMEOUT).deadline();

    qCWarning(LC) << "Locking protocol error: skip the statements for"
                  << (DATABASE_PROTOCOL_BLOCK_TIMEOUT / 1000) << "seconds:" << m_filePath;
}

bool SqliteDb::executeStr(const QString &sql)
{
    const auto sqlUtf8 = sql.toUtf8();

    return execute(sqlUtf8.data());
}

bool SqliteDb::done(SqliteStmt *stmt)
{
    const SqliteStmt::StepResult res = stmt->step();
    const bool ok = (res == SqliteStmt::StepDone && changes() != 0);
    stmt->reset();
    return ok;
}

qint64 SqliteDb::lastInsertRowid() const
{
    return sqlite3_last_insert_rowid(m_db);
}

int SqliteDb::changes() const
{
    return sqlite3_changes(m_db);
}

bool SqliteDb::beginTransaction()
{
    return execute("BEGIN;");
}

bool SqliteDb::beginWriteTransaction()
{
    return execute("BEGIN IMMEDIATE;");
}

bool SqliteDb::endTransaction(bool ok)
{
    if (ok && commitTransaction())
        return true;

    // A failed commit may leave the transaction opened: the next ones couldn't begin
    if (!isAutoCommit()) {
        if (ok) {
            qCWarning(LC) << "Commit transaction error:" << filePath() << errorMessage();
        }

        rollbackTransaction();
    }

    return false;
}

bool SqliteDb::commitTransaction()
{
    return execAlways("COMMIT;"); // ends an open transaction, even if the DB is blocked
}

bool SqliteDb::rollbackTransaction()
{
    return execAlways("ROLLBACK;");
}

bool SqliteDb::isAutoCommit() const
{
    return sqlite3_get_autocommit(m_db) != 0;
}

int SqliteDb::errorCode() const
{
    return sqlite3_errcode(m_db);
}

QString SqliteDb::errorMessage() const
{
    const char *text = sqlite3_errmsg(m_db);

    return QString::fromUtf8(text);
}

int SqliteDb::userVersion()
{
    return DbQuery(this).sql("PRAGMA user_version;").execute().toInt();
}

bool SqliteDb::setUserVersion(int v)
{
    const auto sql = QString("PRAGMA user_version = %1;").arg(v);
    return executeStr(sql);
}

bool SqliteDb::quickCheck()
{
    const QString result = DbQuery(this).sql("PRAGMA quick_check(1);").execute().toString();
    const bool ok = (result == "ok");

    if (!ok) {
        qCWarning(LC) << "Check error:" << filePath()
                      << (result.isEmpty() ? errorMessage() : result);
    }

    return ok;
}

int SqliteDb::fileUserVersion(const QString &filePath, bool checkPages)
{
    SqliteDb db(filePath, SqliteDb::OpenDefaultReadOnly);

    if (!db.open())
        return 0;

    if (checkPages && !db.quickCheck())
        return 0;

    return db.userVersion();
}

QString SqliteDb::encoding()
{
    return DbQuery(this).sql("PRAGMA encoding;").execute().toString();
}

bool SqliteDb::setEncoding(const QString &v)
{
    const auto sql = QString("PRAGMA encoding = '%1';").arg(v);
    return executeStr(sql);
}

SqliteDb::SyncMode SqliteDb::synchronous()
{
    return SyncMode(DbQuery(this).sql("PRAGMA synchronous;").execute().toInt());
}

bool SqliteDb::setSynchronous(SqliteDb::SyncMode syncMode)
{
    const auto sql = QString("PRAGMA synchronous = %1;").arg(QString::number(syncMode));
    return executeStr(sql);
}

bool SqliteDb::setBusyTimeoutMs(int v)
{
    return sqlite3_busy_timeout(m_db, v) == SQLITE_OK;
}

QString SqliteDb::getFtsTableName(const QString &tableName)
{
    return tableName + ftsTableSuffix;
}

QString SqliteDb::migrationOldSchemaName()
{
    return QLatin1String("old");
}

QString SqliteDb::migrationNewSchemaName()
{
    return QLatin1String("main");
}

QString SqliteDb::entityName(const QString &schemaName, const QString &objectName)
{
    return schemaName.isEmpty() ? objectName : schemaName + '.' + objectName;
}

QStringList SqliteDb::tableNames(const QString &schemaName)
{
    QStringList list;

    const auto masterTable = entityName(schemaName, "sqlite_master");
    const auto sql = QString("SELECT name FROM %1"
                             "  WHERE type = 'table'"
                             "    AND name NOT LIKE 'sqlite_%'"
                             "    AND name NOT LIKE '%%2%';")
                             .arg(masterTable, ftsTableSuffix);

    SqliteStmt stmt;
    if (stmt.prepare(this, sql.toLatin1())) {
        while (stmt.step() == SqliteStmt::StepRow) {
            list.append(stmt.columnText());
        }
    }

    return list;
}

QStringList SqliteDb::columnNames(const QString &tableName, const QString &schemaName)
{
    QStringList list;

    const auto schemaTableName = entityName(schemaName, tableName);
    const auto sql = QString("SELECT * FROM %1 WHERE 0 = 1 LIMIT 1;").arg(schemaTableName);

    SqliteStmt stmt;
    if (stmt.prepare(this, sql.toLatin1())) {
        const int n = stmt.columnCount();
        for (int i = 0; i < n; ++i) {
            list.append(stmt.columnName(i));
        }
    }

    return list;
}

bool SqliteDb::import(SqliteDb::MigrateOptions &opt)
{
    // Get the importing DB version
    opt.userVersion = fileUserVersion(opt.backupFilePath);
    if (opt.userVersion == 0)
        return false;

    if (!importDb(opt))
        return false;

    // The tables' sizes changed
    optimize(OptimizeOnOpen);

    return true;
}

bool SqliteDb::migrate(MigrateOptions &opt)
{
    if (!opt.sqlPragmas) {
        opt.sqlPragmas = defaultSqlPragmas;
    }
    execute(opt.sqlPragmas);

    opt.backupFilePath = backupFilePath();

    if (isMigrationUnfinished(opt)) {
        opt.isRetry = true;

        if (!restoreBackup(opt))
            return false;
    }

    // Check version
    const int userVersion = this->userVersion();

    // The DB, which is unavailable, isn't a new one
    if (isProtocolBlocked())
        return false;

    if (userVersion == opt.version)
        return true;

    opt.userVersion = userVersion;

    // Migrate the DB
    const bool isNewDb = (userVersion == 0);
    if (isNewDb) {
        opt.recreate = false;
    }

    return migrateDb(opt, userVersion, isNewDb);
}

bool SqliteDb::openAndMigrate(MigrateOptions &opt)
{
    if (!open()) {
        qCCritical(LC) << "File open error:" << filePath() << errorMessage();
        return false;
    }

    if (!migrate(opt)) {
        qCCritical(LC) << "Migration error" << filePath();
        truncatePersistentWal(); // the close skips a not opened DB
        m_isOpened = false;
        return false;
    }

    // ANALYZE writes the statistics
    if (!isReadOnly()) {
        optimize(OptimizeOnOpen);
    }

    return true;
}

bool SqliteDb::canMigrate(const MigrateOptions &opt) const
{
    if (opt.userVersion > opt.version) {
        qCWarning(LC) << "Cannot open new DB" << opt.userVersion << "from old application"
                      << opt.version;
        return false;
    }

    if (isReadOnly()) {
        qCWarning(LC) << "Cannot migrate a read-only DB";
        return false;
    }

    return true;
}

bool SqliteDb::isMigrationUnfinished(const MigrateOptions &opt)
{
    if (!opt.recreate || isReadOnly())
        return false;

    if (!QFile::exists(opt.backupFilePath))
        return false;

    // An unreadable version isn't the unfinished DB's one
    bool ok = false;
    const int userVersion = DbQuery(this, &ok).sql("PRAGMA user_version;").execute().toInt();

    return ok && userVersion == 0;
}

bool SqliteDb::migrateDb(const MigrateOptions &opt, int userVersion, bool isNewDb)
{
    // Check migration options
    if (!canMigrate(opt))
        return false;

    if (!migrateDbBegin(opt, userVersion, isNewDb))
        return false;

    if (!migrateSchema(opt, userVersion, isNewDb))
        return false;

    return migrateDbEnd(opt);
}

bool SqliteDb::migrateSchema(const MigrateOptions &opt, int userVersion, bool isNewDb)
{
    if (!beginWriteTransaction()) {
        qCCritical(LC) << "Migration begin error:" << errorMessage();
        return false;
    }

    bool ok = migrateSqlScripts(opt, userVersion, isNewDb) && createFtsTables(opt);

    // The re-created DB has no version till its old data is imported
    if (ok && !opt.recreate) {
        ok = setUserVersion(opt.version);
    }

    return endTransaction(ok);
}

bool SqliteDb::migrateSqlScripts(const MigrateOptions &opt, int userVersion, bool isNewDb)
{
    const QDir sqlDir(opt.sqlDir);

    while (userVersion < opt.version) {
        ++userVersion;

        bool ok = true;

        if (userVersion == 1 || !opt.recreate) {
            ok = migrateSqlScript(sqlDir, userVersion);
        }

        if (ok && opt.migrateFunc) {
            ok = opt.migrateFunc(this, userVersion, isNewDb, opt.migrateContext);
        }

        if (!ok) {
            qCCritical(LC) << "Migration error to version:" << userVersion << errorMessage();
            return false;
        }
    }

    return true;
}

bool SqliteDb::migrateSqlScript(const QDir &sqlDir, int userVersion)
{
    const QString filePath = sqlDir.filePath(QString("%1.sql").arg(userVersion));

    QFile file(filePath);
    if (!file.exists())
        return true;

    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        qCWarning(LC) << "Cannot open migration file" << filePath << file.errorString();
        return false;
    }

    const QByteArray data = file.readAll();
    if (data.isEmpty()) {
        qCWarning(LC) << "Migration file is empty" << filePath;
        return false;
    }

    return execute(data.constData());
}

bool SqliteDb::migrateDbBegin(const MigrateOptions &opt, int &userVersion, bool &isNewDb)
{
    // Re-create the DB
    if (!opt.recreate)
        return true;

    userVersion = 0;
    isNewDb = true;

    return clearWithBackup(opt);
}

bool SqliteDb::migrateDbEnd(const MigrateOptions &opt)
{
    // Re-create the DB: End
    if (!opt.recreate)
        return true;

    const bool ok = importBackup(opt);

    // Without the version the next start retries the migration, but only once: the DB is in use
    // after a failed one too, and each retry drops its new data
    if (!ok && !opt.isRetry)
        return false;

    if (!setUserVersion(opt.version))
        return false;

    // Remove the old DB, when the new one can't be lost by a power failure
    if (ok && flushWal()) {
        removeDbFile(opt.backupFilePath);
    }

    return ok;
}

bool SqliteDb::createFtsTables(const MigrateOptions &opt)
{
    for (const FtsTable &ftsTable : opt.ftsTables) {
        if (!createFtsTable(ftsTable)) {
            qCCritical(LC) << "FTS error:" << ftsTable.contentTable << errorMessage();
            return false;
        }
    }

    return true;
}

bool SqliteDb::createFtsTable(const FtsTable &ftsTable)
{
    /*
     * %1: content table name
     * %2: fts table name
     * %3: content rowid column name
     * %4: content column names list
     * %5: triggered new column names list (new.*)
     * %6: triggered old column names list (old.*)
     */
    static const char *const ftsCreateSql =
            "CREATE VIRTUAL TABLE IF NOT EXISTS %2"
            "  USING fts5(%4, content='%1', content_rowid='%3');"
            "CREATE TRIGGER IF NOT EXISTS %2_ai AFTER INSERT ON %1 BEGIN"
            "  INSERT INTO %2(rowid, %4) VALUES (%5);"
            "END;"
            "CREATE TRIGGER IF NOT EXISTS %2_ad AFTER DELETE ON %1 BEGIN"
            "  INSERT INTO %2(%2, rowid, %4) VALUES('delete', %6);"
            "END;"
            "CREATE TRIGGER IF NOT EXISTS %2_au AFTER UPDATE ON %1 BEGIN"
            "  INSERT INTO %2(%2, rowid, %4) VALUES('delete', %6);"
            "  INSERT INTO %2(rowid, %4) VALUES (%5);"
            "END;";

    const auto &contentTableName = ftsTable.contentTable;
    const auto ftsTableName = getFtsTableName(contentTableName);
    const auto &contentRowidName = ftsTable.contentRowid;
    const auto contentColumnNames = ftsTable.columns.join(',');
    const auto newTriggerColumnNames =
            makeTriggerColumnNames(contentRowidName, ftsTable.columns, "new.");
    const auto oldTriggerColumnNames =
            makeTriggerColumnNames(contentRowidName, ftsTable.columns, "old.");

    const auto sql =
            QString(ftsCreateSql)
                    .arg(contentTableName, ftsTableName, contentRowidName, contentColumnNames,
                            newTriggerColumnNames, oldTriggerColumnNames);

    return executeStr(sql);
}

bool SqliteDb::clearWithBackup(const MigrateOptions &opt)
{
    const QString oldEncoding = this->encoding();

    close();

    if (!renameDbFile(m_filePath, opt.backupFilePath))
        return false;

    if (!open()) {
        qCWarning(LC) << "Cannot re-create the DB" << m_filePath;
        close();
        renameDbFile(opt.backupFilePath, m_filePath);
        return false;
    }

    execute(opt.sqlPragmas);
    setEncoding(oldEncoding);

    return true;
}

bool SqliteDb::restoreBackup(const MigrateOptions &opt)
{
    qCWarning(LC) << "Retry the unfinished migration:" << m_filePath;

    close();

    // The unfinished DB's WAL would be merged into the restored one
    const bool ok =
            removeDbFile(m_filePath + "-wal") && renameDbFile(opt.backupFilePath, m_filePath);

    // The unfinished DB stays in use, if it can't be replaced
    if (!open())
        return false;

    execute(opt.sqlPragmas);

    return ok;
}

bool SqliteDb::importBackup(const MigrateOptions &opt)
{
    // Re-import the DB
    return !opt.importOldData || importDb(opt);
}

QString SqliteDb::backupFilePath() const
{
    return m_filePath + ".temp";
}

bool SqliteDb::importDb(const MigrateOptions &opt)
{
    const QString srcSchema = migrationOldSchemaName();
    const QString dstSchema = migrationNewSchemaName();

    const QString &sourceFilePath = opt.backupFilePath;

    if (!attach(srcSchema, sourceFilePath)) {
        qCWarning(LC) << "Cannot attach the DB" << sourceFilePath << "Error:" << errorMessage();
        return false;
    }

    // Import Data
    bool success = beginWriteTransaction();

    // Copy tables
    if (success && opt.autoCopyTables) {
        success = copyTables(srcSchema, dstSchema);
    }

    // Migrate
    if (success && opt.migrateFunc) {
        success = opt.migrateFunc(this, opt.userVersion, /*isNewDb=*/false, opt.migrateContext);
    }

    if (!success) {
        qCCritical(LC) << "Import error:" << sourceFilePath << errorMessage();
    }

    success = endTransaction(success);

    detach(srcSchema);

    return success;
}

bool SqliteDb::copyTables(const QString &srcSchema, const QString &dstSchema)
{
    const QStringList srcTableNames = tableNames(srcSchema);

    for (const QString &tableName : srcTableNames) {
        clearTable(dstSchema, tableName);

        if (!copyTable(srcSchema, dstSchema, tableName))
            return false;
    }

    return true;
}

bool SqliteDb::copyTable(
        const QString &srcSchema, const QString &dstSchema, const QString &tableName)
{
    const QStringList dstColumns = this->columnNames(tableName, dstSchema);
    if (dstColumns.isEmpty()) {
        return true; // new schema doesn't contain old table
    }

    const QStringList srcColumns = this->columnNames(tableName, srcSchema);
    if (srcColumns.isEmpty()) {
        return true; // empty old table
    }

    // Intersect column names
    auto columnsSet = QSet<QString>(srcColumns.constBegin(), srcColumns.constEnd());
    const auto dstColumnsSet = QSet<QString>(dstColumns.constBegin(), dstColumns.constEnd());
    columnsSet.intersect(dstColumnsSet);

    const QStringList columns(columnsSet.constBegin(), columnsSet.constEnd());
    const QString columnNames = columns.join(", ");

    // Insert
    const auto sql = QString("INSERT INTO %1 (%3) SELECT %3 FROM %2;")
                             .arg(entityName(dstSchema, tableName),
                                     entityName(srcSchema, tableName), columnNames);

    return executeStr(sql);
}

bool SqliteDb::clearTable(const QString &dstSchema, const QString &tableName)
{
    const auto sql = QString("DELETE FROM %1;").arg(entityName(dstSchema, tableName));

    return executeStr(sql);
}

SqliteStmt *SqliteDb::stmt(const char *sql)
{
    SqliteStmt *stmt = m_stmts.value(sql);
    if (stmt)
        return stmt;

    // The statement failed by the DB's block isn't cached: it's prepared after the block
    if (isProtocolBlocked()) {
        return &m_blockedStmt;
    }

    stmt = new SqliteStmt();

    // The preparing may start the block
    if (!stmt->prepare(this, sql, SqliteStmt::PreparePersistent) && isProtocolBlocked()) {
        delete stmt;
        return &m_blockedStmt;
    }

    m_stmts.insert(sql, stmt);

    return stmt;
}

void SqliteDb::clearStmts()
{
    qDeleteAll(m_stmts);
    m_stmts.clear();
}

bool SqliteDb::isIoError(int errCode)
{
    return qint8(errCode) == SQLITE_IOERR;
}

bool SqliteDb::isDebugError(int errCode)
{
    return qint8(errCode) == SQLITE_SCHEMA;
}

bool SqliteDb::setErrorLogCallback(SQLITEDB_ERRORLOG_FUNC errorLogFunc, void *context)
{
    return sqlite3_config(SQLITE_CONFIG_LOG, errorLogFunc, context) == SQLITE_OK;
}

void SqliteDb::setWalPersistent(bool v)
{
    g_isWalPersistent = v;
}
