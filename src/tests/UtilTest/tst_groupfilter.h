#pragma once

#include <googletest.h>

#include <util/conf/groupfilter.h>

namespace {

constexpr quint32 g1 = 1u << 0;
constexpr quint32 g2 = 1u << 1;
constexpr quint32 g32 = 1u << 31;

// The filter's bits
constexpr quint64 idNoGroup = 1;
constexpr quint64 id1 = quint64(1) << 1;
constexpr quint64 id2 = quint64(1) << 2;
constexpr quint64 id32 = quint64(1) << 32;

}

TEST(GroupFilterTest, empty)
{
    const GroupFilter filter;
    ASSERT_TRUE(filter.isEmpty());
    ASSERT_EQ(filter, GroupFilter());

    ASSERT_TRUE(filter.isMatched(0));
    ASSERT_TRUE(filter.isMatched(g1));
}

TEST(GroupFilterTest, noGroup)
{
    const GroupFilter included = { .includeMask = idNoGroup };
    ASSERT_FALSE(included.isEmpty());
    ASSERT_TRUE(included.isMatched(0));
    ASSERT_FALSE(included.isMatched(g1));

    const GroupFilter excluded = { .excludeMask = idNoGroup };
    ASSERT_FALSE(excluded.isEmpty());
    ASSERT_FALSE(excluded.isMatched(0));
    ASSERT_TRUE(excluded.isMatched(g1));

    ASSERT_FALSE(included == excluded);
}

TEST(GroupFilterTest, masks)
{
    // Excluded only
    const GroupFilter excluded = { .excludeMask = id1 };
    ASSERT_FALSE(excluded.isEmpty());
    ASSERT_TRUE(excluded.isMatched(0));
    ASSERT_FALSE(excluded.isMatched(g1));
    ASSERT_TRUE(excluded.isMatched(g2));
    ASSERT_FALSE(excluded.isMatched(g1 | g2));

    // Included and excluded
    GroupFilter filter = { .includeMask = id1, .excludeMask = id2 };
    ASSERT_FALSE(filter.isMatched(0));
    ASSERT_TRUE(filter.isMatched(g1));
    ASSERT_FALSE(filter.isMatched(g2));
    ASSERT_FALSE(filter.isMatched(g1 | g2));

    // With No Group
    filter.includeMask = idNoGroup | id1;
    ASSERT_TRUE(filter.isMatched(0));
    ASSERT_TRUE(filter.isMatched(g1));
    ASSERT_FALSE(filter.isMatched(g2));
    ASSERT_FALSE(filter.isMatched(g1 | g2));

    // Without No Group
    filter = { .includeMask = id1, .excludeMask = idNoGroup | id2 };
    ASSERT_FALSE(filter.isMatched(0));
    ASSERT_TRUE(filter.isMatched(g1));
}

TEST(GroupFilterTest, lastGroup)
{
    const GroupFilter included = { .includeMask = id32 };
    ASSERT_FALSE(included.isMatched(0));
    ASSERT_FALSE(included.isMatched(g1));
    ASSERT_TRUE(included.isMatched(g32));
    ASSERT_TRUE(included.isMatched(g1 | g32));

    const GroupFilter excluded = { .excludeMask = id32 };
    ASSERT_TRUE(excluded.isMatched(0));
    ASSERT_TRUE(excluded.isMatched(g1));
    ASSERT_FALSE(excluded.isMatched(g1 | g32));
}
