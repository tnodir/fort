#pragma once

#include <googletest.h>

#include <common/fortcmnutl.h>

#include <util/net/netadapter.h>
#include <util/net/netformatutil.h>

class NetAdapterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void NetAdapterTest::SetUp() { }

void NetAdapterTest::TearDown() { }

TEST_F(NetAdapterTest, systemAdapters)
{
    const auto adapters = NetAdapter::systemAdapters();

    for (const NetAdapter &adapter : adapters) {
        ASSERT_FALSE(adapter.isNull());
        ASSERT_FALSE(adapter.name.isEmpty());

        // Without the loopback
        ASSERT_FALSE(adapter.ip4List.contains(NetFormatUtil::textToIp4("127.0.0.1")));

        const NetAdapter found = NetAdapter::byGuid(adapters, adapter.guid.toLower());
        ASSERT_EQ(found.guid, adapter.guid);
    }

    ASSERT_TRUE(NetAdapter::byGuid(adapters, "{0}").isNull());
}

TEST_F(NetAdapterTest, selectIp)
{
    const ip6_addr_t ip1 = NetFormatUtil::textToIp6("2001:db8::1");
    const ip6_addr_t ip2 = NetFormatUtil::textToIp6("2001:db8::2");
    const ip6_addr_t ip3 = NetFormatUtil::textToIp6("2001:db8::3");

    const NetAdapter adapter = { .ip4List = { 1, 2 }, .ip6List = { ip1, ip2 } };

    ASSERT_EQ(adapter.selectIp4(0), 1u);
    ASSERT_EQ(adapter.selectIp4(2), 2u);
    ASSERT_EQ(adapter.selectIp4(3), 1u);

    ip6_addr_t ip = adapter.selectIp6(ip2);
    ASSERT_EQ(fort_ip6_cmp(&ip, &ip2), 0);
    ip = adapter.selectIp6(ip3);
    ASSERT_EQ(fort_ip6_cmp(&ip, &ip1), 0);

    ip = NetAdapter().selectIp6(ip1);
    ASSERT_EQ(ip.lo64 | ip.hi64, 0u);
    ASSERT_EQ(NetAdapter().selectIp4(1), 0u);
}
