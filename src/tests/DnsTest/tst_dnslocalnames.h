#pragma once

#include <googletest.h>

#include <dns/dnslocalnames.h>

class DnsLocalNamesTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void DnsLocalNamesTest::SetUp() { }

void DnsLocalNamesTest::TearDown() { }

TEST_F(DnsLocalNamesTest, singleLabel)
{
    const DnsLocalNames localNames;

    ASSERT_TRUE(localNames.isLocal(u"nas"));
    ASSERT_TRUE(localNames.isLocal(u"NAS."));

    ASSERT_FALSE(localNames.isLocal(u""));
    ASSERT_FALSE(localNames.isLocal(u"."));
}

TEST_F(DnsLocalNamesTest, specialDomains)
{
    const DnsLocalNames localNames;

    ASSERT_TRUE(localNames.isLocal(u"nas.lan"));
    ASSERT_TRUE(localNames.isLocal(u"Printer.Local."));
    ASSERT_TRUE(localNames.isLocal(u"a.b.home.arpa"));
    ASSERT_TRUE(localNames.isLocal(u"home.arpa"));
    ASSERT_TRUE(localNames.isLocal(u"dc.corp"));

    ASSERT_FALSE(localNames.isLocal(u"example.com"));
    ASSERT_FALSE(localNames.isLocal(u"a.notlan"));
    ASSERT_FALSE(localNames.isLocal(u"mylan.com"));
    ASSERT_FALSE(localNames.isLocal(u"lan.example.com"));
    ASSERT_FALSE(localNames.isLocal(u"arpa.example"));
}

TEST_F(DnsLocalNamesTest, reverseDomains)
{
    const DnsLocalNames localNames;

    ASSERT_TRUE(localNames.isLocal(u"1.0.168.192.in-addr.arpa"));
    ASSERT_TRUE(localNames.isLocal(u"4.3.2.10.in-addr.arpa."));
    ASSERT_TRUE(localNames.isLocal(u"1.0.16.172.in-addr.arpa"));
    ASSERT_TRUE(localNames.isLocal(u"1.0.31.172.in-addr.arpa"));
    ASSERT_TRUE(localNames.isLocal(u"1.0.254.169.in-addr.arpa"));
    ASSERT_TRUE(localNames.isLocal(
            u"1.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.8.E.F.ip6.arpa"));
    ASSERT_TRUE(localNames.isLocal(
            u"1.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.D.F.ip6.arpa"));

    ASSERT_FALSE(localNames.isLocal(u"1.0.15.172.in-addr.arpa"));
    ASSERT_FALSE(localNames.isLocal(u"1.0.32.172.in-addr.arpa"));
    ASSERT_FALSE(localNames.isLocal(u"8.8.8.8.in-addr.arpa"));
    ASSERT_FALSE(localNames.isLocal(u"1.0.168.193.in-addr.arpa"));
    ASSERT_FALSE(localNames.isLocal(
            u"1.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.c.e.f.ip6.arpa"));
    ASSERT_FALSE(localNames.isLocal(
            u"1.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.2.ip6.arpa"));
}

TEST_F(DnsLocalNamesTest, searchDomains)
{
    DnsLocalNames localNames;

    ASSERT_FALSE(localNames.isLocal(u"nas.fritz.box"));

    localNames.setSearchDomains({ "Fritz.Box.", "corp.example.com" });

    ASSERT_TRUE(localNames.isLocal(u"nas.fritz.box"));
    ASSERT_TRUE(localNames.isLocal(u"NAS.FRITZ.BOX."));
    ASSERT_TRUE(localNames.isLocal(u"fritz.box"));
    ASSERT_TRUE(localNames.isLocal(u"a.b.corp.example.com"));

    ASSERT_FALSE(localNames.isLocal(u"myfritz.box"));
    ASSERT_FALSE(localNames.isLocal(u"example.com"));
    ASSERT_FALSE(localNames.isLocal(u"www.example.com"));

    // The constants stay
    ASSERT_TRUE(localNames.isLocal(u"nas.lan"));

    localNames.setSearchDomains({});

    ASSERT_FALSE(localNames.isLocal(u"nas.fritz.box"));
}

TEST_F(DnsLocalNamesTest, multicastName)
{
    DnsLocalNames localNames;

    ASSERT_EQ(localNames.multicastName(u"NAS."), "nas");
    ASSERT_EQ(localNames.multicastName(u"Printer.Local."), "printer.local");
    ASSERT_EQ(localNames.multicastName(u"a.b.local"), "a.b.local");

    ASSERT_EQ(localNames.multicastName(u"nas.fritz.box"), "");

    localNames.setSearchDomains({ "Fritz.Box." });

    ASSERT_EQ(localNames.multicastName(u"NAS.fritz.box"), "nas");

    ASSERT_EQ(localNames.multicastName(u""), "");
    ASSERT_EQ(localNames.multicastName(u"fritz.box"), "");
    ASSERT_EQ(localNames.multicastName(u"a.nas.fritz.box"), "");
    ASSERT_EQ(localNames.multicastName(u"nas.myfritz.box"), "");
    ASSERT_EQ(localNames.multicastName(u"nas.lan"), "");
    ASSERT_EQ(localNames.multicastName(u"local.example.com"), "");
}
