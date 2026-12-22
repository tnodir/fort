#pragma once

#include <googletest.h>

#include <hostinfo/hostinfocache.h>
#include <hostinfo/hostinfomanager.h>
#include <model/connlistmodel.h>
#include <model/connrowcomparator.h>
#include <util/ioc/ioccontainer.h>
#include <util/net/netformatutil.h>

#include <mocks/mockappinfocache.h>

class CountingAppInfoCache : public MockAppInfoCache
{
public:
    QString appName(const QString &appPath) override
    {
        ++callCount;
        return names.value(appPath);
    }

    int callCount = 0;

    QHash<QString, QString> names;
};

class ConnRowComparatorTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    static ConnRow appRow(const QString &appPath);
    static ConnRow hostRow(const char *ipText);

    void setHostName(const ConnRow &connRow, const QString &hostName);

    int compareApps(const ConnRow &a, const ConnRow &b);
    int compareHosts(const ConnRow &a, const ConnRow &b);

protected:
    IocContainer m_ioc;

    NiceMock<CountingAppInfoCache> m_appInfoCache;
    HostInfoCache m_hostInfoCache;

    ConnRowComparator m_comparator;
};

void ConnRowComparatorTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<HostInfoCache>(m_hostInfoCache);

    // Don't look up the addresses really
    m_hostInfoCache.findChild<HostInfoManager *>()->abortWorkers();
}

ConnRow ConnRowComparatorTest::appRow(const QString &appPath)
{
    ConnRow connRow;
    connRow.appPath = appPath;
    return connRow;
}

ConnRow ConnRowComparatorTest::hostRow(const char *ipText)
{
    ConnRow connRow;

    bool isIPv6 = false;
    EXPECT_TRUE(NetFormatUtil::textToIp(ipText, connRow.remoteIp, isIPv6));
    connRow.isIPv6 = isIPv6;

    return connRow;
}

void ConnRowComparatorTest::setHostName(const ConnRow &connRow, const QString &hostName)
{
    m_hostInfoCache.hostName(connRow.remoteIp, connRow.isIPv6);

    emit m_hostInfoCache.findChild<HostInfoManager *>()->lookupFinished(
            NetFormatUtil::ipToText(connRow.remoteIp, connRow.isIPv6), hostName);
}

int ConnRowComparatorTest::compareApps(const ConnRow &a, const ConnRow &b)
{
    return m_comparator.compare(a, b, ConnListColumn::Program);
}

int ConnRowComparatorTest::compareHosts(const ConnRow &a, const ConnRow &b)
{
    return m_comparator.compare(a, b, ConnListColumn::RemoteHostName);
}

TEST_F(ConnRowComparatorTest, appNamesCached)
{
    const ConnRow a = appRow("a.exe");
    const ConnRow b = appRow("b.exe");

    m_appInfoCache.names = { { "a.exe", "Zip" }, { "b.exe", "browser" } };

    for (int i = 0; i < 10; ++i) {
        ASSERT_GT(compareApps(a, b), 0);
        ASSERT_LT(compareApps(b, a), 0);
        ASSERT_EQ(compareApps(a, a), 0);
    }

    ASSERT_EQ(m_appInfoCache.callCount, 2);

    ASSERT_FALSE(m_comparator.refreshNames());

    // The order is kept till the refresh
    m_appInfoCache.names["a.exe"] = "Archiver";
    ASSERT_GT(compareApps(a, b), 0);

    ASSERT_TRUE(m_comparator.refreshNames());
    ASSERT_LT(compareApps(a, b), 0);
}

TEST_F(ConnRowComparatorTest, hostNames)
{
    const ConnRow a = hostRow("10.0.0.1");
    const ConnRow b = hostRow("10.0.0.2");
    const ConnRow c = hostRow("fe80::1");

    // By the addresses
    ASSERT_LT(compareHosts(a, b), 0);
    ASSERT_NE(compareHosts(a, c), 0);

    setHostName(a, "zeta.test");
    ASSERT_LT(compareHosts(a, b), 0);

    ASSERT_TRUE(m_comparator.refreshNames());
    ASSERT_GT(compareHosts(a, b), 0);
    ASSERT_FALSE(m_comparator.refreshNames());

    // The name evicted from the cache is kept
    m_hostInfoCache.clear();
    ASSERT_FALSE(m_comparator.refreshNames());
    ASSERT_GT(compareHosts(a, b), 0);

    // The host name asked by the program
    ConnRow d = a;
    d.remoteHost = "alpha.test";
    ASSERT_LT(compareHosts(d, a), 0);
}

TEST_F(ConnRowComparatorTest, hostNamesTrimmed)
{
    const ConnRow a = hostRow("10.0.0.1");
    const ConnRow b = hostRow("10.0.0.2");
    const ConnRow c = hostRow("10.0.0.3");

    setHostName(a, "zeta.test");
    setHostName(b, "yankee.test");
    ASSERT_GT(compareHosts(a, c), 0);
    ASSERT_GT(compareHosts(b, c), 0);

    // The names can't be got again
    m_hostInfoCache.clear();

    // Not many names of the removed rows
    m_comparator.trimHostNames({ b, c });
    ASSERT_GT(compareHosts(a, c), 0);

    // Only the names of the rows are kept
    m_comparator.trimHostNames({ b });
    ASSERT_LT(compareHosts(a, c), 0);
    ASSERT_GT(compareHosts(b, c), 0);
}
