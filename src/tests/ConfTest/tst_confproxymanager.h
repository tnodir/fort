#pragma once

#include <QSignalSpy>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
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

    const auto storedPassword = [&] {
        return DbQuery(confManager.sqliteDb())
                .sql("SELECT hex(password) FROM proxy;")
                .execute()
                .toString();
    };

    QSignalSpy addedSpy(&confProxyManager, &ConfProxyManager::proxyAdded);
    QSignalSpy updatedSpy(&confProxyManager, &ConfProxyManager::proxyUpdated);
    QSignalSpy localsSpy(&confProxyManager, &ConfProxyManager::proxyLocalsMaskChanged);

    Proxy proxy;
    proxy.proxyLocals = true;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;
    proxy.userName = "user";
    proxy.password = "secret";

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(proxy.proxyId, 1);
    ASSERT_EQ(addedSpy.count(), 1);
    ASSERT_EQ(localsSpy.count(), 1);
    ASSERT_EQ(confProxyManager.proxyLocalsMask(), 0x1u);

    // The password is stored encrypted
    const QString stored = storedPassword();
    ASSERT_FALSE(stored.isEmpty());
    ASSERT_FALSE(stored.contains(QByteArray("secret").toHex(), Qt::CaseInsensitive));

    ASSERT_EQ(firstProxy(confProxyManager).password, "secret");

    // Without the locals and the password
    proxy.proxyLocals = false;
    proxy.password.clear();

    ASSERT_TRUE(confProxyManager.addOrUpdateProxy(proxy));
    ASSERT_EQ(updatedSpy.count(), 1);
    ASSERT_EQ(localsSpy.count(), 2);
    ASSERT_EQ(confProxyManager.proxyLocalsMask(), 0u);

    ASSERT_TRUE(DbQuery(confManager.sqliteDb())
                    .sql("SELECT password IS NULL FROM proxy;")
                    .execute()
                    .toBool());
    ASSERT_TRUE(firstProxy(confProxyManager).password.isEmpty());
}

TEST_F(ConfProxyManagerTest, deleteProxy)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfAppManager confAppManager;
    ConfProxyManager confProxyManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfAppManager>(confAppManager);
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

#if !defined(FORT_WIN7_COMPAT)
    ASSERT_TRUE(confAppManager.isProxyEnabled());
#endif

    QSignalSpy removedSpy(&confProxyManager, &ConfProxyManager::proxyRemoved);

    ASSERT_TRUE(confProxyManager.deleteProxy(proxy.proxyId));
    ASSERT_EQ(removedSpy.count(), 1);

    // The Program has no Proxy
    ASSERT_TRUE(
            DbQuery(confManager.sqliteDb()).sql("SELECT proxy_id FROM app;").execute().isNull());

    ASSERT_FALSE(confAppManager.isProxyEnabled());
}
