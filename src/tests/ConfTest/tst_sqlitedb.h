#pragma once

#include <QTemporaryDir>

#include <googletest.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqliteutilbase.h>
#include <util/fileutil.h>

class SqliteDbTest : public Test, public SqliteUtilBase
{
public:
    SqliteDb *sqliteDb() const override { return m_db.data(); }

    // Test interface
protected:
    void SetUp() override;
    void TearDown() override;

    bool createDb(int value);
    int readValue(quint32 openFlags = SqliteDb::OpenDefaultReadOnly) const;

    // Creates the DB of the version 1, to be re-created by migrateDb(): its two equal rows
    // can't be imported into a unique column
    bool createOldDb(int value);

    // Migrates to the version 2 by the "1.sql" with the table's column definition
    bool migrateDb(const char *columnSql, SQLITEDB_MIGRATE_FUNC migrateFunc = nullptr);

    bool setValue(int value) const;

    int dbVersion() const { return SqliteDb::fileUserVersion(m_filePath); }

    qint64 walSize() const { return FileUtil::fileSize(m_filePath + "-wal"); }

    QString backupFilePath() const { return m_filePath + ".temp"; }

protected:
    QTemporaryDir m_tempDir;
    QString m_filePath;

    QScopedPointer<SqliteDb> m_db;
};

void SqliteDbTest::SetUp()
{
    ASSERT_TRUE(m_tempDir.isValid());

    m_filePath = m_tempDir.filePath("test.db");
}

void SqliteDbTest::TearDown()
{
    m_db.reset();

    SqliteDb::setWalPersistent(false);
}

bool SqliteDbTest::createDb(int value)
{
    m_db.reset(new SqliteDb(m_filePath));

    return m_db->open() && m_db->execute("PRAGMA journal_mode = WAL;")
            && m_db->execute("CREATE TABLE t(v INTEGER);")
            && DbQuery(m_db.data()).sql("INSERT INTO t(v) VALUES(?1);").vars({ value }).executeOk();
}

bool SqliteDbTest::createOldDb(int value)
{
    const bool ok = createDb(value) && setValue(value) && m_db->setUserVersion(1);

    m_db->close();

    return ok;
}

bool SqliteDbTest::migrateDb(const char *columnSql, SQLITEDB_MIGRATE_FUNC migrateFunc)
{
    const QByteArray sql = QByteArray("CREATE TABLE t(") + columnSql + ");";
    if (!FileUtil::writeFileData(m_tempDir.filePath("1.sql"), sql))
        return false;

    const QByteArray sqlDir = m_tempDir.path().toUtf8();

    SqliteDb::MigrateOptions opt = {
        .sqlDir = sqlDir.constData(),
        .version = 2,
        .recreate = true,
        .migrateFunc = migrateFunc,
    };

    m_db.reset(new SqliteDb(m_filePath));

    const bool ok = m_db->openAndMigrate(opt);

    m_db->close();

    return ok;
}

bool SqliteDbTest::setValue(int value) const
{
    SqliteDb db(m_filePath);

    return db.open()
            && DbQuery(&db).sql("INSERT INTO t(v) VALUES(?1);").vars({ value }).executeOk();
}

int SqliteDbTest::readValue(quint32 openFlags) const
{
    SqliteDb db(m_filePath, openFlags);
    if (!db.open())
        return -1;

    return DbQuery(&db).sql("SELECT v FROM t;").execute().toInt();
}

TEST_F(SqliteDbTest, walRemoved)
{
    ASSERT_TRUE(createDb(1));
    ASSERT_GT(walSize(), 0);

    m_db->close();
    ASSERT_FALSE(FileUtil::fileExists(m_filePath + "-wal"));
    ASSERT_FALSE(FileUtil::fileExists(m_filePath + "-shm"));
}

TEST_F(SqliteDbTest, walPersistent)
{
    SqliteDb::setWalPersistent(true);

    ASSERT_TRUE(createDb(1));
    ASSERT_GT(walSize(), 0);

    m_db->close();
    ASSERT_TRUE(FileUtil::fileExists(m_filePath + "-wal"));
    ASSERT_TRUE(FileUtil::fileExists(m_filePath + "-shm"));
    ASSERT_EQ(walSize(), 0);

    // A read-only connection doesn't remove them either
    ASSERT_EQ(readValue(), 1);
    ASSERT_TRUE(FileUtil::fileExists(m_filePath + "-wal"));
    ASSERT_TRUE(FileUtil::fileExists(m_filePath + "-shm"));

    // The files of the replaced DB aren't merged into the new one
    ASSERT_TRUE(FileUtil::removeFile(m_filePath));
    ASSERT_TRUE(createDb(2));
    m_db->close();
    ASSERT_EQ(readValue(), 2);
}

TEST_F(SqliteDbTest, walPersistentMigrationFailed)
{
    SqliteDb::setWalPersistent(true);

    ASSERT_TRUE(createOldDb(1));

    // The new DB's schema is created, the import fails
    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/none",
        .version = 2,
        .migrateFunc =
                [](SqliteDb *db, int, bool isNewDb, void *) {
                    return isNewDb && db->execute("CREATE TABLE IF NOT EXISTS t(v INTEGER);");
                },
    };

    m_db.reset(new SqliteDb(m_filePath));
    ASSERT_FALSE(m_db->openAndMigrate(opt));
    ASSERT_FALSE(m_db->isOpened());
    ASSERT_GT(walSize(), 0);

    m_db->close();
    ASSERT_TRUE(FileUtil::fileExists(m_filePath + "-wal"));
    ASSERT_EQ(walSize(), 0);
}

TEST_F(SqliteDbTest, removeDbFilesToCleanOpen)
{
    SqliteDb::setWalPersistent(true);

    ASSERT_TRUE(createDb(1));
    m_db->close();

    // Closed cleanly
    removeDbFilesToCleanOpen();
    ASSERT_EQ(readValue(), 1);

    // Not closed: the WAL has the data
    ASSERT_TRUE(FileUtil::writeFile(m_filePath + "-wal", "data"));
    removeDbFilesToCleanOpen();
    ASSERT_FALSE(FileUtil::fileExists(m_filePath));
}

TEST_F(SqliteDbTest, migrateNewDbFailed)
{
    // The first script is executed, the second step fails
    ASSERT_FALSE(migrateDb(
            "v INTEGER", [](SqliteDb *, int version, bool, void *) { return version < 2; }));
    ASSERT_EQ(dbVersion(), 0);

    // Migrated from the start
    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_FALSE(FileUtil::fileExists(backupFilePath()));
}

TEST_F(SqliteDbTest, recreateDb)
{
    ASSERT_TRUE(createOldDb(1));

    ASSERT_TRUE(migrateDb("v INTEGER, n INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
    ASSERT_FALSE(FileUtil::fileExists(backupFilePath()));
}

TEST_F(SqliteDbTest, recreateDbScriptFailed)
{
    ASSERT_TRUE(createOldDb(1));

    // Without the schema there is no data to lose: retried until it succeeds
    for (int i = 0; i < 3; ++i) {
        ASSERT_FALSE(migrateDb("bad sql,"));
        ASSERT_EQ(dbVersion(), 0);
        ASSERT_EQ(SqliteDb::fileUserVersion(backupFilePath()), 1);
    }

    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
}

TEST_F(SqliteDbTest, recreateDbImportRetried)
{
    ASSERT_TRUE(createOldDb(1));

    ASSERT_FALSE(migrateDb("v INTEGER UNIQUE"));
    ASSERT_EQ(dbVersion(), 0);
    ASSERT_EQ(SqliteDb::fileUserVersion(backupFilePath()), 1);

    // The new DB is used till the restart
    ASSERT_TRUE(setValue(5));

    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
    ASSERT_FALSE(FileUtil::fileExists(backupFilePath()));
}

TEST_F(SqliteDbTest, recreateDbImportFailedTwice)
{
    const char *const columnSql = "v INTEGER UNIQUE";

    ASSERT_TRUE(createOldDb(1));

    ASSERT_FALSE(migrateDb(columnSql));
    ASSERT_EQ(dbVersion(), 0);

    ASSERT_FALSE(migrateDb(columnSql));
    ASSERT_EQ(dbVersion(), 2);

    // The new DB's data isn't dropped anymore
    ASSERT_TRUE(setValue(5));
    ASSERT_TRUE(migrateDb(columnSql));
    ASSERT_EQ(readValue(), 5);

    ASSERT_EQ(SqliteDb::fileUserVersion(backupFilePath()), 1);
}

TEST_F(SqliteDbTest, recreateDbInterrupted)
{
    ASSERT_TRUE(createOldDb(1));

    // Stopped before the new DB's creation
    ASSERT_TRUE(QFile::rename(m_filePath, backupFilePath()));

    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
    ASSERT_FALSE(FileUtil::fileExists(backupFilePath()));
}

TEST_F(SqliteDbTest, recreateDbBackupLocked)
{
    ASSERT_TRUE(createOldDb(1));

    // The old backup can't be replaced
    ASSERT_TRUE(FileUtil::writeFile(backupFilePath(), "data"));
    {
        QFile file(backupFilePath());
        ASSERT_TRUE(file.open(QFile::ReadOnly));

        ASSERT_FALSE(migrateDb("v INTEGER"));
        ASSERT_EQ(dbVersion(), 1);
        ASSERT_EQ(readValue(), 1);
    }

    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
}

TEST_F(SqliteDbTest, recreateDbUnfinishedLocked)
{
    ASSERT_TRUE(createOldDb(1));
    ASSERT_FALSE(migrateDb("v INTEGER UNIQUE"));
    ASSERT_TRUE(setValue(5));

    // The unfinished DB is opened by a client: it stays in use
    {
        SqliteDb db(m_filePath, SqliteDb::OpenDefaultReadOnly);
        ASSERT_TRUE(db.open());
        ASSERT_EQ(db.userVersion(), 0);

        ASSERT_FALSE(migrateDb("v INTEGER"));
        ASSERT_EQ(readValue(), 5);
        ASSERT_EQ(SqliteDb::fileUserVersion(backupFilePath()), 1);
    }

    ASSERT_TRUE(migrateDb("v INTEGER"));
    ASSERT_EQ(dbVersion(), 2);
    ASSERT_EQ(readValue(), 1);
}
