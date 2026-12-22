#pragma once

#include <googletest.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

class DbQueryTest : public Test
{
    // Test interface
protected:
    void SetUp() override { ASSERT_TRUE(m_db.open()); }

    // Walk the rows' numbers till the maximum
    bool walkRows(const char *sql, int maxNumber = 9);

protected:
    SqliteDb m_db { ":memory:" };

    QList<int> m_numbers;
};

bool DbQueryTest::walkRows(const char *sql, int maxNumber)
{
    m_numbers.clear();

    return DbQuery(&m_db).sql(sql).walkRows([&](const SqliteStmt &stmt) {
        m_numbers.append(stmt.columnInt(0));
        return m_numbers.last() < maxNumber;
    });
}

TEST_F(DbQueryTest, walkRows)
{
    ASSERT_TRUE(walkRows("SELECT 1 WHERE 0;"));
    ASSERT_TRUE(m_numbers.isEmpty());

    ASSERT_TRUE(walkRows("VALUES (1), (2), (3);"));
    ASSERT_EQ(m_numbers, QList<int>({ 1, 2, 3 }));

    // Stopped
    ASSERT_FALSE(walkRows("VALUES (1), (2), (3);", /*maxNumber=*/2));
    ASSERT_EQ(m_numbers, QList<int>({ 1, 2 }));

    // Not prepared
    ASSERT_FALSE(walkRows("SELECT id FROM none;"));
    ASSERT_TRUE(m_numbers.isEmpty());

    // The second row's error: an integer overflow
    ASSERT_FALSE(walkRows("SELECT abs(column1) FROM (VALUES (1), (-9223372036854775807 - 1));"));
    ASSERT_EQ(m_numbers, QList<int>({ 1 }));
}
