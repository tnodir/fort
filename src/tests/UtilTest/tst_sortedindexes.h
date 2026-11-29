#pragma once

#include <QVector>

#include <googletest.h>

#include <util/model/sortedindexes.h>

class SortedIndexesTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    bool isLess(int i, int j) const;
    void sortValues();

    QVector<int> m_values;
    SortedIndexes m_sorted;
};

void SortedIndexesTest::SetUp()
{
    m_values = { 30, 10, 20, 10, 40 };

    sortValues();
}

void SortedIndexesTest::TearDown() { }

bool SortedIndexesTest::isLess(int i, int j) const
{
    // The equal ones by the index
    return m_values[i] != m_values[j] ? m_values[i] < m_values[j] : i < j;
}

void SortedIndexesTest::sortValues()
{
    m_sorted.sort(m_values.size(), [&](int i, int j) { return isLess(i, j); });
}

TEST_F(SortedIndexesTest, sort)
{
    ASSERT_EQ(m_sorted.indexes(), QVector<int>({ 1, 3, 2, 0, 4 }));
}

TEST_F(SortedIndexesTest, insertRow)
{
    m_values.append(10);
    const int index = m_values.size() - 1;

    const int row = m_sorted.insertRow(index, [&](int i, int j) { return isLess(i, j); });
    ASSERT_EQ(row, 2);

    m_sorted.insert(row, index);
    ASSERT_EQ(m_sorted.indexes(), QVector<int>({ 1, 3, 5, 2, 0, 4 }));
}

TEST_F(SortedIndexesTest, removeRange)
{
    // Remove the items 1..2 from { 1, 3, 2, 0, 4 }
    ASSERT_TRUE(m_sorted.isRowIn(0, 1, 2));
    ASSERT_FALSE(m_sorted.isRowIn(1, 1, 2));
    ASSERT_TRUE(m_sorted.isRowIn(2, 1, 2));

    ASSERT_EQ(m_sorted.runFirstRow(2, 1, 2), 2);
    m_sorted.removeRows(2, 2);

    ASSERT_EQ(m_sorted.runFirstRow(0, 1, 2), 0);
    m_sorted.removeRows(0, 0);

    m_sorted.shiftRemoved(1, 2);
    ASSERT_EQ(m_sorted.indexes(), QVector<int>({ 1, 0, 2 }));
}

TEST_F(SortedIndexesTest, runFirstRow)
{
    // The rows 0..2 hold the items 1, 3, 2
    ASSERT_EQ(m_sorted.runFirstRow(2, 1, 3), 0);
    ASSERT_EQ(m_sorted.runFirstRow(3, 0, 1), 3);
}
