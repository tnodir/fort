#pragma once

#include <QSignalSpy>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <conf/bind.h>
#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <util/ioc/ioccontainer.h>
#include <util/net/netformatutil.h>

namespace {

const char *const testAdapterGuid = "{11111111-2222-3333-4444-555555555555}";

class TestConfBindManager : public ConfBindManager
{
public:
    using ConfBindManager::onAddressesChanged;

    void setIp4(const QVector<quint32> &ip4List)
    {
        m_adapters = { { .guid = testAdapterGuid, .name = "VPN", .ip4List = ip4List } };
    }

protected:
    QVector<NetAdapter> loadAdapters() const override { return m_adapters; }

private:
    QVector<NetAdapter> m_adapters;
};

}

class ConfBindManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

protected:
    Bind addBind(bool bindUdp = true);

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    TestConfBindManager m_confBindManager;
};

void ConfBindManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfBindManager>(m_confBindManager);

    m_confManager.setUp();
}

void ConfBindManagerTest::TearDown() { }

Bind ConfBindManagerTest::addBind(bool bindUdp)
{
    Bind bind;
    bind.bindUdp = bindUdp;
    bind.name = "Bind";
    bind.adapterGuid = testAdapterGuid;

    m_confBindManager.addOrUpdateBind(bind);

    return bind;
}

TEST_F(ConfBindManagerTest, addOrUpdateBind)
{
    m_confBindManager.setIp4({ 0x0A080002 });

    QSignalSpy addedSpy(&m_confBindManager, &ConfBindManager::bindAdded);
    QSignalSpy updatedSpy(&m_confBindManager, &ConfBindManager::bindUpdated);
    QSignalSpy driverSpy(&m_confBindManager, &ConfBindManager::driverBindsChanged);

    Bind bind = addBind();
    ASSERT_EQ(bind.bindId, 1);
    ASSERT_EQ(addedSpy.count(), 1);
    ASSERT_EQ(driverSpy.count(), 1);
    ASSERT_EQ(m_confBindManager.driverBinds().ip4[0], 0x0A080002u);
    ASSERT_EQ(m_confBindManager.driverBinds().udp_mask, 0x1u);
    ASSERT_EQ(m_confBindManager.adapterByGuid(testAdapterGuid).name, "VPN");

    // The name isn't written to the driver
    bind.name = "Renamed";
    ASSERT_TRUE(m_confBindManager.addOrUpdateBind(bind));
    ASSERT_EQ(updatedSpy.count(), 1);
    ASSERT_EQ(driverSpy.count(), 1);

    bind.bindUdp = false;
    ASSERT_TRUE(m_confBindManager.addOrUpdateBind(bind));
    ASSERT_EQ(driverSpy.count(), 2);
    ASSERT_EQ(m_confBindManager.driverBinds().udp_mask, 0u);

    // A deleted one
    bind.bindId = 2;
    ASSERT_FALSE(m_confBindManager.addOrUpdateBind(bind));

    // No such interface
    bind.bindId = 1;
    bind.adapterGuid = "{0}";
    ASSERT_TRUE(m_confBindManager.addOrUpdateBind(bind));
    ASSERT_EQ(m_confBindManager.driverBinds().ip4[0], 0u);
    ASSERT_TRUE(m_confBindManager.adapterByGuid(bind.adapterGuid).isNull());
}

TEST_F(ConfBindManagerTest, addressesChanged)
{
    m_confBindManager.setIp4({ 0x0A080002 });
    addBind();

    QSignalSpy driverSpy(&m_confBindManager, &ConfBindManager::driverBindsChanged);

    const auto &binds = m_confBindManager.driverBinds();

    // The current address is kept, while the interface has it
    m_confBindManager.setIp4({ 0x0A080003, 0x0A080002 });
    m_confBindManager.onAddressesChanged();
    ASSERT_EQ(driverSpy.count(), 0);
    ASSERT_EQ(binds.ip4[0], 0x0A080002u);

    m_confBindManager.setIp4({ 0x0A080003 });
    m_confBindManager.onAddressesChanged();
    ASSERT_EQ(driverSpy.count(), 1);
    ASSERT_EQ(binds.ip4[0], 0x0A080003u);

    // Disconnected
    m_confBindManager.setIp4({});
    m_confBindManager.onAddressesChanged();
    ASSERT_EQ(driverSpy.count(), 2);
    ASSERT_EQ(binds.ip4[0], 0u);
}

TEST_F(ConfBindManagerTest, deleteBind)
{
    const Bind bind = addBind();

    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("INSERT INTO app(path, origin_path, name, is_wildcard, blocked,"
                         "    creat_time, bind_id)"
                         "  VALUES('a', 'a', 'a', 0, 0, 0, 1);")
                    .executeOk());

    QSignalSpy removedSpy(&m_confBindManager, &ConfBindManager::bindRemoved);

    ASSERT_TRUE(m_confBindManager.deleteBind(bind.bindId));
    ASSERT_EQ(removedSpy.count(), 1);
    ASSERT_EQ(m_confBindManager.driverBinds().udp_mask, 0u);

    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("SELECT bind_id IS NULL FROM app;")
                    .execute()
                    .toBool());
}
