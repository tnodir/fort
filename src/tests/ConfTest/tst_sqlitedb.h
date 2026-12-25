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

    qint64 walSize() const { return FileUtil::fileSize(m_filePath + "-wal"); }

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

    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/none",
        .version = 1,
        .migrateFunc = [](SqliteDb *, int, bool, void *) { return false; },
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
