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
    constexpr quint32 g1 = 1u << 0;
    constexpr quint32 g2 = 1u << 1;

    ConnListFilter filter;
    ASSERT_FALSE(filter.hasGroupFilter());
    ASSERT_TRUE(filter.isGroupMatched(0));
    ASSERT_TRUE(filter.isGroupMatched(g1));

    // Include No Group only
    filter.setNoGroup(Qt::Checked);
    ASSERT_FALSE(filter.isEmpty());
    ASSERT_TRUE(filter.hasGroupFilter());
    ASSERT_TRUE(filter.isGroupMatched(0));
    ASSERT_FALSE(filter.isGroupMatched(g1));

    // Exclude No Group only
    filter.setNoGroup(Qt::Unchecked);
    ASSERT_TRUE(filter.hasGroupFilter());
    ASSERT_FALSE(filter.isGroupMatched(0));
    ASSERT_TRUE(filter.isGroupMatched(g1));

    // Exclude group 1 only (No Group neutral)
    filter.setNoGroup(Qt::PartiallyChecked);
    filter.setExcludeGroups(g1);
    ASSERT_TRUE(filter.isGroupMatched(0));
    ASSERT_FALSE(filter.isGroupMatched(g1));
    ASSERT_TRUE(filter.isGroupMatched(g2));
    ASSERT_FALSE(filter.isGroupMatched(g1 | g2));

    // Include group 1, exclude group 2
    filter.setIncludeGroups(g1);
    filter.setExcludeGroups(g2);
    ASSERT_FALSE(filter.isGroupMatched(0));
    ASSERT_TRUE(filter.isGroupMatched(g1));
    ASSERT_FALSE(filter.isGroupMatched(g2));
    ASSERT_FALSE(filter.isGroupMatched(g1 | g2));

    // Include group 1 and No Group, exclude group 2
    filter.setNoGroup(Qt::Checked);
    ASSERT_TRUE(filter.isGroupMatched(0));
    ASSERT_TRUE(filter.isGroupMatched(g1));
    ASSERT_FALSE(filter.isGroupMatched(g2));
    ASSERT_FALSE(filter.isGroupMatched(g1 | g2));

    // Reset
    filter.setIncludeGroups(0);
    filter.setExcludeGroups(0);
    filter.setNoGroup(Qt::PartiallyChecked);
    ASSERT_FALSE(filter.hasGroupFilter());
    ASSERT_TRUE(filter.isEmpty());
    ASSERT_TRUE(filter.isGroupMatched(0));
    ASSERT_TRUE(filter.isGroupMatched(g1));
}
