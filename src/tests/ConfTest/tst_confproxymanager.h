#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <sqlite/dbquery.h>

#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/firewallconf.h>
#include <conf/proxy.h>
#include <util/ioc/ioccontainer.h>

class ConfProxyManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void ConfProxyManagerTest::SetUp() { }

void ConfProxyManagerTest::TearDown() { }

namespace {

Proxy firstProxy(const ConfProxyManager &confProxyManager)
{
    Proxy firstProxy;

    confProxyManager.walkProxies([&](const Proxy &proxy) {
        firstProxy = proxy;
        return false;
    });

    return firstProxy;
}

}

TEST_F(ConfProxyManagerTest, addOrUpdateProxy)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    QSignalSpy addedSpy(&confProxyManager, &ConfProxyManager::proxyAdded);
    QSignalSpy updatedSpy(&confProxyManager, &ConfProxyManager::proxyUpdated);
    QSignalSpy masksSpy(&confProxyManager, &ConfProxyManager::proxyMasksChanged);

    Proxy proxy;
    proxy.proxyLocals = true;
    proxy.filterLocalhost = true;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;
    proxy.userName = "user";
    proxy.password = "secret";

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(proxy.proxyId, 1);
    ASSERT_EQ(addedSpy.count(), 1);
    ASSERT_EQ(masksSpy.count(), 1);
    ASSERT_EQ(confProxyManager.proxyMasks().locals_mask, 0x1u);
    ASSERT_EQ(confProxyManager.proxyMasks().loopback_mask, 0x1u);
    ASSERT_EQ(confProxyManager.proxyMasks().ipv6_mask, 0x1u);
    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0x1u);
    ASSERT_TRUE(firstProxy(confProxyManager).filterLocalhost);
    ASSERT_TRUE(firstProxy(confProxyManager).proxyIPv6);
    ASSERT_TRUE(firstProxy(confProxyManager).proxyUdp);

    ASSERT_EQ(firstProxy(confProxyManager).password, "secret");
    ASSERT_EQ(confProxyManager.proxyPasswordById(proxy.proxyId), "secret");

    // Without the locals, IPv6 and the password
    proxy.proxyLocals = false;
    proxy.filterLocalhost = false;
    proxy.proxyIPv6 = false;
    proxy.password.clear();

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(updatedSpy.count(), 1);
    ASSERT_EQ(updatedSpy.at(0).at(0).toUInt(), proxy.proxyId);
    ASSERT_EQ(masksSpy.count(), 2);
    ASSERT_EQ(confProxyManager.proxyMasks().locals_mask, 0u);
    ASSERT_EQ(confProxyManager.proxyMasks().loopback_mask, 0u);
    ASSERT_EQ(confProxyManager.proxyMasks().ipv6_mask, 0u);
    ASSERT_FALSE(firstProxy(confProxyManager).filterLocalhost);
    ASSERT_FALSE(firstProxy(confProxyManager).proxyIPv6);

    ASSERT_TRUE(DbQuery(confManager.sqliteDb())
                    .sql("SELECT password IS NULL FROM proxy;")
                    .execute()
                    .toBool());
    ASSERT_TRUE(firstProxy(confProxyManager).password.isEmpty());
}

TEST_F(ConfProxyManagerTest, proxyUdpMask)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    QSignalSpy masksSpy(&confProxyManager, &ConfProxyManager::proxyMasksChanged);

    Proxy socks5;
    socks5.name = "SOCKS5";
    socks5.host = "127.0.0.1";
    socks5.port = 1080;

    Proxy http = socks5;
    http.type = ProxyTypeHttp;
    http.name = "HTTP";

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(socks5));
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(http));
    ASSERT_EQ(http.proxyId, 2);

    // The HTTP Proxy doesn't take UDP; both take IPv6
    ASSERT_EQ(masksSpy.count(), 2);
    ASSERT_EQ(confProxyManager.proxyMasks().ipv6_mask, 0x3u);
    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0x1u);

    // Without UDP
    socks5.proxyUdp = false;
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(socks5));
    ASSERT_EQ(masksSpy.count(), 3);
    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0u);
    ASSERT_FALSE(firstProxy(confProxyManager).proxyUdp);

    // The HTTP Proxy changed to SOCKS5
    http.type = ProxyTypeSocks5;
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(http));
    ASSERT_EQ(masksSpy.count(), 4);
    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0x2u);
}

TEST_F(ConfProxyManagerTest, proxyDnsMask)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    Proxy socks5;
    socks5.name = "SOCKS5";
    socks5.host = "127.0.0.1";
    socks5.port = 1080;

    Proxy http = socks5;
    http.type = ProxyTypeHttp;
    http.name = "HTTP";
    http.proxyDns = true;

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(socks5));
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(http));
    ASSERT_EQ(http.proxyId, 2);

    // Of the HTTP Proxy too
    ASSERT_EQ(confProxyManager.proxyDnsMask(), 0x2u);
    ASSERT_FALSE(firstProxy(confProxyManager).proxyDns);

    QSignalSpy masksSpy(&confProxyManager, &ConfProxyManager::proxyMasksChanged);

    // Not in the driver's masks
    socks5.proxyDns = true;
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(socks5));
    ASSERT_EQ(masksSpy.count(), 0);
    ASSERT_EQ(confProxyManager.proxyDnsMask(), 0x3u);
    ASSERT_TRUE(firstProxy(confProxyManager).proxyDns);

    ASSERT_TRUE(confProxyManager.deleteProxy(http.proxyId));
    ASSERT_EQ(confProxyManager.proxyDnsMask(), 0x1u);
}

TEST_F(ConfProxyManagerTest, zones)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    QSignalSpy masksSpy(&confProxyManager, &ConfProxyManager::proxyMasksChanged);

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;
    proxy.zones = { .accept_mask = 0x3, .reject_mask = 0x4 };

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(masksSpy.count(), 1);
    ASSERT_EQ(confProxyManager.proxyMasks().zones[0].accept_mask, 0x3u);
    ASSERT_EQ(confProxyManager.proxyMasks().zones[0].reject_mask, 0x4u);

    Proxy loaded;
    ASSERT_TRUE(confProxyManager.loadProxyById(loaded, proxy.proxyId));
    ASSERT_TRUE(loaded.isZonesEqual(proxy));
    ASSERT_TRUE(firstProxy(confProxyManager).isZonesEqual(proxy));

    // The changed Zones are the changed options
    proxy.zones.reject_mask = 0;
    ASSERT_FALSE(proxy.isOptionsEqual(loaded));

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(masksSpy.count(), 2);
    ASSERT_EQ(confProxyManager.proxyMasks().zones[0].reject_mask, 0u);

    // The unchanged ones aren't
    proxy.notes = "Notes";
    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(masksSpy.count(), 2);
}

TEST_F(ConfProxyManagerTest, updateProxyName)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(confProxyManager.proxyNameById(proxy.proxyId), "Proxy");

    QSignalSpy updatedSpy(&confProxyManager, &ConfProxyManager::proxyUpdated);
    QSignalSpy renamedSpy(&confProxyManager, &ConfProxyManager::proxyRenamed);

    ASSERT_TRUE(confProxyManager.updateProxyName(proxy.proxyId, "Renamed"));
    ASSERT_EQ(renamedSpy.count(), 1);
    ASSERT_EQ(updatedSpy.count(), 0);

    // The names' cache is cleared
    ASSERT_EQ(confProxyManager.proxyNameById(proxy.proxyId), "Renamed");
}

TEST_F(ConfProxyManagerTest, deleteProxy)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));

    ASSERT_TRUE(DbQuery(confManager.sqliteDb())
                    .sql("INSERT INTO app(path, blocked, creat_time, proxy_id)"
                         "  VALUES('C:\\test.exe', 0, 0, ?1);")
                    .vars({ proxy.proxyId })
                    .executeOk());

    QSignalSpy removedSpy(&confProxyManager, &ConfProxyManager::proxyRemoved);

    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0x1u);

    ASSERT_TRUE(confProxyManager.deleteProxy(proxy.proxyId));
    ASSERT_EQ(removedSpy.count(), 1);
    ASSERT_FALSE(removedSpy.at(0).at(1).toBool()); // not the default Proxy

    // The masks are re-read
    ASSERT_EQ(confProxyManager.proxyMasks().udp_mask, 0u);

    // The Program has no Proxy
    ASSERT_TRUE(
            DbQuery(confManager.sqliteDb()).sql("SELECT proxy_id FROM app;").execute().isNull());

    // The missing Proxy's name is cached till its id is reused
    ASSERT_TRUE(confProxyManager.proxyNameById(proxy.proxyId).isEmpty());

    Proxy newProxy = proxy;
    newProxy.proxyId = 0;
    newProxy.name = "New";

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(newProxy));
    ASSERT_EQ(newProxy.proxyId, proxy.proxyId);
    ASSERT_EQ(confProxyManager.proxyNameById(newProxy.proxyId), "New");
}

TEST_F(ConfProxyManagerTest, resetDefaultProxy)
{
    QTemporaryDir tempDir;
    IniFileSettings settings(tempDir.filePath("test.ini"));

    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfProxyManager confProxyManager;

    ioc.set<FortSettings>(settings);
    ioc.set<ConfManager>(confManager);
    ioc.set<ConfProxyManager>(confProxyManager);

    confManager.setUp();

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));

    const auto savedDefaultProxyId = [&] {
        FirewallConf savedConf;
        settings.readConfIni(savedConf);
        return savedConf.defaultProxy().proxyId;
    };

    FirewallConf &conf = confManager.conf();
    conf.setDefaultProxy({ .allPrograms = true, .proxyId = proxy.proxyId });
    ASSERT_TRUE(confManager.saveFlags());
    ASSERT_EQ(savedDefaultProxyId(), proxy.proxyId);

    // The existing default Proxy stays
    confProxyManager.resetMissingDefaultProxy();
    ASSERT_EQ(conf.defaultProxy().proxyId, proxy.proxyId);

    QSignalSpy removedSpy(&confProxyManager, &ConfProxyManager::proxyRemoved);

    ASSERT_TRUE(confProxyManager.deleteProxy(proxy.proxyId));
    ASSERT_EQ(removedSpy.count(), 1);
    ASSERT_TRUE(removedSpy.at(0).at(1).toBool()); // the default Proxy

    // The default Proxy is reset and saved
    ASSERT_EQ(conf.defaultProxy().proxyId, 0);
    ASSERT_TRUE(conf.defaultProxy().allPrograms); // stays for the next default Proxy
    ASSERT_EQ(savedDefaultProxyId(), 0);

    // The missing default Proxy is reset and saved
    conf.setDefaultProxy({ .allPrograms = true, .proxyId = proxy.proxyId });
    ASSERT_TRUE(confManager.saveFlags());

    confProxyManager.resetMissingDefaultProxy();
    ASSERT_EQ(conf.defaultProxy().proxyId, 0);
    ASSERT_TRUE(conf.defaultProxy().allPrograms); // stays for the next default Proxy
    ASSERT_EQ(savedDefaultProxyId(), 0);
}

TEST_F(ConfProxyManagerTest, validate)
{
    Proxy proxy;
    ASSERT_EQ(proxy.validate(), Proxy::FieldName);

    proxy.name = "Proxy";
    ASSERT_EQ(proxy.validate(), Proxy::FieldHost);

    proxy.host = "127.0.0.1";
    ASSERT_EQ(proxy.validate(), Proxy::FieldPort);

    proxy.port = 1080;
    proxy.userName = QString(255, 'u');
    proxy.password = QString(127, QChar(0x0436)); // 254 bytes in UTF-8
    ASSERT_EQ(proxy.validate(), Proxy::FieldNone);

    proxy.password += QChar(0x0436); // 256 bytes
    ASSERT_EQ(proxy.validate(), Proxy::FieldPassword);

    // HTTP sends them in Base64
    proxy.type = ProxyTypeHttp;
    ASSERT_EQ(proxy.validate(), Proxy::FieldNone);

    proxy.type = ProxyTypeSocks5;
    proxy.password.clear();
    proxy.userName += 'u';
    ASSERT_EQ(proxy.validate(), Proxy::FieldUserName);
}
