#pragma once

#include <googletest.h>

#include <util/conf/conn.h>
#include <util/conf/connlistfilter.h>

class ConnListFilterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void ConnListFilterTest::SetUp() { }

void ConnListFilterTest::TearDown() { }

TEST_F(ConnListFilterTest, empty)
{
    ConnListFilter filter;
    ASSERT_TRUE(filter.isEmpty());
    ASSERT_EQ(filter.filterValue(ConnListFilter::FilterBlocked), Qt::PartiallyChecked);

    Conn conn;
    conn.blocked = true;
    conn.inbound = true;
    ASSERT_TRUE(filter.isMatched(conn));
}

TEST_F(ConnListFilterTest, values)
{
    ConnListFilter filter;
    filter.setFilterValue(ConnListFilter::FilterBlocked, Qt::Checked);
    filter.setFilterValue(ConnListFilter::FilterInbound, Qt::Unchecked);

    ASSERT_FALSE(filter.isEmpty());
    ASSERT_EQ(filter.filterValue(ConnListFilter::FilterBlocked), Qt::Checked);
    ASSERT_EQ(filter.filterValue(ConnListFilter::FilterInbound), Qt::Unchecked);
    ASSERT_EQ(filter.filterValue(ConnListFilter::FilterAlerted), Qt::PartiallyChecked);

    Conn conn;
    conn.blocked = true;
    conn.alerted = true; // not filtered
    ASSERT_TRUE(filter.isMatched(conn));

    conn.inbound = true;
    ASSERT_FALSE(filter.isMatched(conn));

    conn.inbound = false;
    conn.blocked = false;
    ASSERT_FALSE(filter.isMatched(conn));
}

TEST_F(ConnListFilterTest, app)
{
    ConnListFilter filter;
    filter.setApp({ .confAppId = 1 });

    ASSERT_FALSE(filter.isEmpty());

    // The program is matched by the search's SQL
    ASSERT_TRUE(filter.isMatched(Conn()));
}

TEST_F(ConnListFilterTest, reset)
{
    ConnListFilter filter;
    filter.setFilterValue(ConnListFilter::FilterTerminated, Qt::Checked);
    filter.setFilterValue(ConnListFilter::FilterTerminated, Qt::Unchecked);

    Conn conn;
    ASSERT_TRUE(filter.isMatched(conn));

    conn.terminated = true;
    ASSERT_FALSE(filter.isMatched(conn));

    filter.setFilterValue(ConnListFilter::FilterTerminated, Qt::PartiallyChecked);
    ASSERT_TRUE(filter.isEmpty());
    ASSERT_TRUE(filter.isMatched(conn));
}

TEST_F(ConnListFilterTest, groups)
{
    ConnListFilter filter;
    filter.setGroupFilter({ .includeMask = 1 });

    ASSERT_FALSE(filter.isEmpty());

    // The program's Groups are matched by the search
    ASSERT_TRUE(filter.isMatched(Conn()));

    filter.setGroupFilter({});
    ASSERT_TRUE(filter.isEmpty());
}
