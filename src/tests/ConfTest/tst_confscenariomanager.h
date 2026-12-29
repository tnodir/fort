#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confscenariomanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/firewallconf.h>
#include <conf/group.h>
#include <conf/inioptions.h>
#include <conf/proxy.h>
#include <conf/scenario.h>
#include <control/control.h>
#include <form/scenario/scenarioscontroller.h>
#include <fortglobal.h>
#include <model/scenariolistmodel.h>
#include <rpc/confscenariomanagerrpc.h>
#include <util/ioc/ioccontainer.h>
#include <util/json/jsonutil.h>

class ConfScenarioManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();

protected:
    FirewallConf &conf() { return m_confManager.conf(); }

    quint8 addGroup(bool enabled);
    quint8 addProxy();
    quint8 addScenario(const QString &name);

    Scenario loadScenario(int scenarioId) const;

    static FirewallConf::FilterMode filterMode(const Scenario &scenario);

    // The service's side of the client's call
    static ProcessCommandResult processRpc(Control::Command command, const QVariantList &args);

    // The value in the DB's row, not the active Scenario's current one
    QVariant rowValue(const char *column, int scenarioId);

    // The first set of the values, saved
    void setupHomeValues(quint8 proxyId);
    void checkHomeValues(quint8 proxyId);

    // The other values of all the Scenario's fields, saved
    void setupPublicValues();
    void checkPublicValues();

protected:
    QTemporaryDir m_dir;

    IocContainer m_ioc;

    IniFileSettings m_settings { m_dir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfGroupManager m_confGroupManager;
    ConfProxyManager m_confProxyManager;
    ConfScenarioManager m_confScenarioManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    NiceMock<MockDriverManager> m_driverManager;
};

void ConfScenarioManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfGroupManager>(m_confGroupManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfScenarioManager>(m_confScenarioManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<DriverManager>(m_driverManager);

    m_confManager.setUp();

    m_settings.readConfIni(conf());
    conf().resetEdited();
}

quint8 ConfScenarioManagerTest::addGroup(bool enabled)
{
    Group group;
    group.enabled = enabled;
    group.groupName = "Group";

    return m_confGroupManager.addOrUpdateGroup(group) ? group.groupId : 0;
}

quint8 ConfScenarioManagerTest::addProxy()
{
    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;

    return m_confProxyManager.addOrUpdateProxy(proxy) ? proxy.proxyId : 0;
}

quint8 ConfScenarioManagerTest::addScenario(const QString &name)
{
    Scenario scenario = m_confScenarioManager.newScenario();
    scenario.name = name;

    return m_confScenarioManager.addScenario(scenario) ? scenario.scenarioId : 0;
}

Scenario ConfScenarioManagerTest::loadScenario(int scenarioId) const
{
    Scenario scenario;
    EXPECT_TRUE(m_confScenarioManager.loadScenarioById(scenario, scenarioId));

    return scenario;
}

FirewallConf::FilterMode ConfScenarioManagerTest::filterMode(const Scenario &scenario)
{
    return FirewallConf(scenario.flags).filterMode();
}

ProcessCommandResult ConfScenarioManagerTest::processRpc(
        Control::Command command, const QVariantList &args)
{
    EXPECT_EQ(Control::managerByCommand(command), Control::Rpc_ConfScenarioManager);

    ProcessCommandResult r;
    EXPECT_TRUE(
            ConfScenarioManagerRpc::processServerCommand({ .command = command, .args = args }, r));

    EXPECT_EQ(r.isSendResult, Control::commandRequiresValidation(command));

    return r;
}

QVariant ConfScenarioManagerTest::rowValue(const char *column, int scenarioId)
{
    return DbQuery(m_confManager.sqliteDb())
            .sql(QString("SELECT %1 FROM scenario WHERE scenario_id = ?1;").arg(column))
            .vars({ scenarioId })
            .execute();
}

// The Groups: the first one is on, the second one is off
void ConfScenarioManagerTest::setupHomeValues(quint8 proxyId)
{
    conf().setFilterMode(FirewallConf::ModeAskToConnect);
    conf().setBlockTrafficIndex(FirewallConf::BlockTrafficNone);
    conf().setFilterLocals(false);
    conf().setFilterLocalNet(true);
    conf().setSpeedLimiterEnabled(false);
    conf().setProxyEnabled(true);
    conf().setDefaultProxy({ .allPrograms = true, .proxyId = proxyId });
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, true));
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(2, false));
}

void ConfScenarioManagerTest::checkHomeValues(quint8 proxyId)
{
    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);

    // The current conf and the saved one
    for (const FirewallConf *c : { &conf(), &iniConf }) {
        ASSERT_EQ(c->filterMode(), FirewallConf::ModeAskToConnect);
        ASSERT_EQ(c->blockTrafficIndex(), FirewallConf::BlockTrafficNone);
        ASSERT_FALSE(c->filterLocals());
        ASSERT_TRUE(c->filterLocalNet());
        ASSERT_FALSE(c->speedLimiterEnabled());
        ASSERT_TRUE(c->proxyEnabled());
        ASSERT_TRUE(c->defaultProxy().allPrograms);
        ASSERT_EQ(c->defaultProxy().proxyId, proxyId);
    }

    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x1u);
}

void ConfScenarioManagerTest::setupPublicValues()
{
    conf().setFilterMode(FirewallConf::ModeBlockAll);
    conf().setBlockTrafficIndex(FirewallConf::BlockTrafficInetLan);
    conf().setFilterLocals(true);
    conf().setFilterLocalNet(false);
    conf().setSpeedLimiterEnabled(true);
    conf().setProxyEnabled(false);
    conf().setDefaultProxy({});
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, false));
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(2, true));
}

void ConfScenarioManagerTest::checkPublicValues()
{
    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);

    for (const FirewallConf *c : { &conf(), &iniConf }) {
        ASSERT_EQ(c->filterMode(), FirewallConf::ModeBlockAll);
        ASSERT_EQ(c->blockTrafficIndex(), FirewallConf::BlockTrafficInetLan);
        ASSERT_TRUE(c->filterLocals());
        ASSERT_FALSE(c->filterLocalNet());
        ASSERT_TRUE(c->speedLimiterEnabled());
        ASSERT_FALSE(c->proxyEnabled());
        ASSERT_EQ(c->defaultProxy(), DefaultProxy());
    }

    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x2u);
}

TEST_F(ConfScenarioManagerTest, defaultScenario)
{
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);

    QList<int> ids;
    ASSERT_TRUE(m_confScenarioManager.walkScenarios([&](const Scenario &scenario) {
        ids.append(scenario.scenarioId);
        return true;
    }));
    ASSERT_EQ(ids, QList<int>({ Scenario::DefaultId }));

    // The existing one stays
    m_confScenarioManager.resetMissingScenario();
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);
}

TEST_F(ConfScenarioManagerTest, addScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));

    QSignalSpy addedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioAdded);

    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_EQ(addedSpy.count(), 1);
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId); // isn't switched

    // The copy of the current values
    const Scenario scenario = loadScenario(2);
    ASSERT_EQ(scenario.name, "Home");
    ASSERT_TRUE(scenario.modTime.isValid());
    ASSERT_TRUE(scenario.defaultProxy.allPrograms);
    ASSERT_EQ(scenario.defaultProxy.proxyId, proxyId);
    ASSERT_EQ(scenario.groupsOnMask, 0x1u);
    ASSERT_EQ(scenario.flags, conf().scenarioFlags());

    const QStringList flagKeys = { "allowAllNew", "appAllowAll", "appBlockAll", "askToConnect",
        "blockInetTraffic", "blockLanTraffic", "blockTraffic", "filterLocalNet", "filterLocals",
        "proxyEnabled", "speedLimiterEnabled" };
    ASSERT_EQ(scenario.flags.keys(), flagKeys);

    // The free id is reused
    ASSERT_EQ(addScenario("Work"), 3);
    ASSERT_TRUE(m_confScenarioManager.deleteScenario(2));
    ASSERT_EQ(addScenario("Public"), 2);
}

TEST_F(ConfScenarioManagerTest, addScenarioMaxCount)
{
    for (int i = 1; i < Scenario::MaxCount; ++i) {
        ASSERT_EQ(addScenario("Name"), i + 1);
    }

    ASSERT_EQ(addScenario("Name"), 0);
}

TEST_F(ConfScenarioManagerTest, switchScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();

    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));
    ASSERT_EQ(addScenario("Home"), 2);

    // The changes of the active one are kept on its leaving
    ASSERT_NO_FATAL_FAILURE(setupPublicValues());

    QSignalSpy groupSpy(&m_confGroupManager, &ConfGroupManager::groupUpdated);
    QSignalSpy confSpy(&m_confManager, &ConfManager::confChanged);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(groupSpy.count(), 1);
    ASSERT_EQ(confSpy.count(), 1);
    ASSERT_TRUE(confSpy.at(0).at(0).toBool()); // only the flags

    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));
    ASSERT_EQ(conf().scenarioId(), 2);

    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);
    ASSERT_EQ(iniConf.scenarioId(), 2);

    // The active one again
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(confSpy.count(), 1);

    // Its name isn't lost on its leaving
    ASSERT_TRUE(m_confScenarioManager.switchScenario(Scenario::DefaultId));
    ASSERT_NO_FATAL_FAILURE(checkPublicValues());
    ASSERT_EQ(loadScenario(2).name, "Home");

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));

    // The missing one
    ASSERT_FALSE(m_confScenarioManager.switchScenario(9));
    ASSERT_EQ(conf().scenarioId(), 2);
    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));

    // The same Groups
    ASSERT_EQ(addScenario("Work"), 3);
    groupSpy.clear();
    ASSERT_TRUE(m_confScenarioManager.switchScenario(3));
    ASSERT_EQ(conf().scenarioId(), 3);
    ASSERT_EQ(groupSpy.count(), 0);
}

TEST_F(ConfScenarioManagerTest, switchScenarioModTime)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_EQ(addScenario("Work"), 3);
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));

    const auto resetModTime = [&] {
        return DbQuery(m_confManager.sqliteDb())
                .sql("UPDATE scenario SET mod_time = 1000;")
                .executeOk();
    };
    const auto isModTimeUpdated = [&](int scenarioId) {
        return rowValue("mod_time", scenarioId).toLongLong() != 1000;
    };

    // Not edited
    ASSERT_TRUE(resetModTime());
    ASSERT_TRUE(m_confScenarioManager.switchScenario(3));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_FALSE(isModTimeUpdated(2));
    ASSERT_FALSE(isModTimeUpdated(3));

    // The edited flags: only the left one's
    conf().setFilterLocals(!conf().filterLocals());
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_TRUE(m_confScenarioManager.switchScenario(3));
    ASSERT_TRUE(isModTimeUpdated(2));
    ASSERT_FALSE(isModTimeUpdated(3));

    // The edited Group
    ASSERT_TRUE(resetModTime());
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, false));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_FALSE(isModTimeUpdated(2));
    ASSERT_TRUE(isModTimeUpdated(3));

    // Edited and reverted
    ASSERT_TRUE(resetModTime());
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, false));
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, true));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(3));
    ASSERT_FALSE(isModTimeUpdated(2));
}

TEST_F(ConfScenarioManagerTest, initialAutoLearnLeft)
{
    conf().setFilterMode(FirewallConf::ModeAskToConnect);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Home"), 2);

    Fort::ini().saveInitialAutoLearnSeconds(DEFAULT_AUTO_LEARN_SECONDS);
    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());

    // The active one is shown as is
    ASSERT_EQ(filterMode(loadScenario(Scenario::DefaultId)), FirewallConf::ModeAutoLearn);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(Fort::ini().autoLearnSeconds(), 0);
    ASSERT_EQ(filterMode(loadScenario(Scenario::DefaultId)), FirewallConf::ModeAskToConnect);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(Scenario::DefaultId));
    ASSERT_EQ(conf().filterMode(), FirewallConf::ModeAskToConnect);

    // Not the initial one: set by the user without a limit
    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(filterMode(loadScenario(Scenario::DefaultId)), FirewallConf::ModeAutoLearn);
}

TEST_F(ConfScenarioManagerTest, initialAutoLearnNewScenario)
{
    Fort::ini().saveInitialAutoLearnSeconds(DEFAULT_AUTO_LEARN_SECONDS);
    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    conf().setBlockTrafficIndex(FirewallConf::BlockTrafficInet);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_EQ(addScenario("Home"), 2);

    const Scenario scenario = loadScenario(2);
    ASSERT_EQ(filterMode(scenario), FirewallConf::ModeAskToConnect);

    // The other flags are the current ones
    FirewallConf askConf(conf().scenarioFlags());
    askConf.setFilterMode(FirewallConf::ModeAskToConnect);
    ASSERT_EQ(scenario.flags, askConf.scenarioFlags());

    // The current mode stays
    ASSERT_EQ(conf().filterMode(), FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(Fort::ini().isInitialAutoLearn());
}

TEST_F(ConfScenarioManagerTest, userAutoLearnKept)
{
    conf().setFilterMode(FirewallConf::ModeAskToConnect);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Home"), 2);

    Fort::ini().setInitialAutoLearnSeconds(DEFAULT_AUTO_LEARN_SECONDS);
    Fort::ini().setAutoLearnSeconds(120);
    Fort::ini().saveAndClear();
    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_EQ(addScenario("Work"), 3);
    ASSERT_EQ(filterMode(loadScenario(3)), FirewallConf::ModeAutoLearn);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(filterMode(loadScenario(Scenario::DefaultId)), FirewallConf::ModeAutoLearn);
    ASSERT_EQ(Fort::ini().autoLearnSeconds(), 120);
}

TEST_F(ConfScenarioManagerTest, otherFlagsStay)
{
    ASSERT_EQ(addScenario("Home"), 2);

    // Not of the Scenarios
    conf().setFilterEnabled(false);
    conf().setStealthMode(true);
    conf().setGroupBlocked(false);
    conf().setActivePeriodId(3);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));

    ASSERT_FALSE(conf().filterEnabled());
    ASSERT_TRUE(conf().stealthMode());
    ASSERT_FALSE(conf().groupBlocked());
    ASSERT_EQ(conf().activePeriodId(), 3);
}

TEST_F(ConfScenarioManagerTest, activeScenarioValues)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));

    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));

    // The row is stale, the loaded one isn't
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x3u);

    const Scenario scenario = loadScenario(2);
    ASSERT_EQ(scenario.name, "Home");
    ASSERT_EQ(scenario.groupsOnMask, 0x1u);
    ASSERT_EQ(scenario.defaultProxy.proxyId, proxyId);
    ASSERT_EQ(scenario.flags, conf().scenarioFlags());

    ASSERT_TRUE(m_confScenarioManager.walkScenarios([&](const Scenario &s) {
        EXPECT_EQ(s.isValuesEqual(scenario), s.scenarioId == 2);
        return true;
    }));
}

TEST_F(ConfScenarioManagerTest, updateInactiveScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));
    ASSERT_EQ(addScenario("Home"), 2);

    const Scenario original = loadScenario(2);
    Scenario scenario = original;
    scenario.name = "Public";
    scenario.notes = "Notes";
    scenario.groupsOnMask = 0x2;
    scenario.defaultProxy = {};
    scenario.flags["filterLocals"] = true;

    QSignalSpy updatedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioUpdated);
    QSignalSpy confSpy(&m_confManager, &ConfManager::confChanged);

    ASSERT_TRUE(m_confScenarioManager.updateScenario(scenario, original));
    ASSERT_EQ(updatedSpy.count(), 1);
    ASSERT_EQ(updatedSpy.at(0).at(0).toInt(), 2);

    const Scenario saved = loadScenario(2);
    ASSERT_EQ(saved.name, "Public");
    ASSERT_EQ(saved.notes, "Notes");
    ASSERT_TRUE(saved.isValuesEqual(scenario));

    // The current values aren't changed
    ASSERT_EQ(confSpy.count(), 0);
    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));

    // The deleted one
    ASSERT_TRUE(m_confScenarioManager.deleteScenario(2));
    ASSERT_FALSE(m_confScenarioManager.updateScenario(scenario, original));
}

TEST_F(ConfScenarioManagerTest, updateActiveScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));

    const Scenario original = loadScenario(Scenario::DefaultId);

    // Changed elsewhere meanwhile
    conf().setBlockTrafficIndex(FirewallConf::BlockTrafficInet);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, false));

    QSignalSpy confSpy(&m_confManager, &ConfManager::confChanged);

    // The name only
    Scenario scenario = original;
    scenario.name = "Home";

    ASSERT_TRUE(m_confScenarioManager.updateScenario(scenario, original));
    ASSERT_EQ(loadScenario(Scenario::DefaultId).name, "Home");
    ASSERT_EQ(confSpy.count(), 0);

    // The Filter Mode and the second Group: applied at once
    FirewallConf editedConf(original.flags);
    editedConf.setFilterMode(FirewallConf::ModeAllowAll);
    scenario.flags = editedConf.scenarioFlags();
    scenario.groupsOnMask |= 0x2;

    ASSERT_TRUE(m_confScenarioManager.updateScenario(scenario, original));
    ASSERT_EQ(confSpy.count(), 1);
    ASSERT_EQ(conf().filterMode(), FirewallConf::ModeAllowAll);
    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x2u);

    // The others aren't reverted
    ASSERT_EQ(conf().blockTrafficIndex(), FirewallConf::BlockTrafficInet);
    ASSERT_EQ(conf().defaultProxy().proxyId, proxyId);
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);

    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);
    ASSERT_EQ(iniConf.filterMode(), FirewallConf::ModeAllowAll);
    ASSERT_EQ(iniConf.blockTrafficIndex(), FirewallConf::BlockTrafficInet);
}

TEST_F(ConfScenarioManagerTest, deleteScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));
    ASSERT_EQ(addScenario("Public"), 2);
    ASSERT_EQ(addScenario("Work"), 3);

    QSignalSpy removedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioRemoved);
    QSignalSpy confSpy(&m_confManager, &ConfManager::confChanged);

    // The default one
    ASSERT_FALSE(m_confScenarioManager.deleteScenario(Scenario::DefaultId));
    ASSERT_EQ(removedSpy.count(), 0);
    ASSERT_FALSE(rowValue("name", Scenario::DefaultId).isNull());

    // An inactive one
    ASSERT_TRUE(m_confScenarioManager.deleteScenario(3));
    ASSERT_EQ(removedSpy.count(), 1);
    ASSERT_EQ(confSpy.count(), 0);
    ASSERT_TRUE(rowValue("name", 3).isNull());

    // The active one: switched to the default one
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_NO_FATAL_FAILURE(setupPublicValues());

    ASSERT_TRUE(m_confScenarioManager.deleteScenario(2));
    ASSERT_EQ(removedSpy.count(), 2);
    ASSERT_TRUE(rowValue("name", 2).isNull());
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);
    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));
}

TEST_F(ConfScenarioManagerTest, groupAddedDeleted)
{
    ASSERT_EQ(addScenario("Home"), 2);

    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(false), 2);
    ASSERT_EQ(rowValue("groups_on_mask", 1).toUInt(), 0x1u);
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x1u);

    // On in the Scenario, though disabled now
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, false));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x1u);

    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(2, true));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(Scenario::DefaultId));
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x3u);

    // The deleted Group's id is reused: off in all the Scenarios
    ASSERT_TRUE(m_confGroupManager.deleteGroup(2));
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x1u);

    ASSERT_EQ(addGroup(false), 2);
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x1u);

    // The edited Group isn't changed in them
    Group group;
    ASSERT_TRUE(m_confGroupManager.loadGroupById(group, 2));
    group.enabled = true;
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));
    ASSERT_EQ(rowValue("groups_on_mask", 2).toUInt(), 0x1u);
}

TEST_F(ConfScenarioManagerTest, lastGroup)
{
    for (int i = 1; i <= 32; ++i) {
        ASSERT_EQ(addGroup(i == 32), i);
    }
    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x80000000u);

    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(32, false));
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(1, true));

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x80000000u);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(Scenario::DefaultId));
    ASSERT_EQ(m_confGroupManager.enabledGroupsMask(), 0x1u);
}

TEST_F(ConfScenarioManagerTest, proxyDeleted)
{
    const quint8 proxyId = addProxy();
    ASSERT_EQ(proxyId, 1);
    ASSERT_EQ(addProxy(), 2);

    conf().setDefaultProxy({ .allPrograms = true, .proxyId = proxyId });
    ASSERT_EQ(addScenario("Home"), 2);

    conf().setDefaultProxy({ .allPrograms = true, .proxyId = 2 });
    ASSERT_EQ(addScenario("Work"), 3);

    conf().setDefaultProxy({});
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confProxyManager.deleteProxy(proxyId));

    ASSERT_TRUE(rowValue("proxy_id", 2).isNull());
    ASSERT_TRUE(loadScenario(2).defaultProxy.allPrograms); // stays for the next default Proxy
    ASSERT_EQ(rowValue("proxy_id", 3).toInt(), 2);

    // The reused id isn't of the Scenario
    ASSERT_EQ(addProxy(), proxyId);
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_EQ(conf().defaultProxy().proxyId, 0);
}

TEST_F(ConfScenarioManagerTest, missingFlag)
{
    conf().setSpeedLimiterEnabled(false);
    conf().setFilterLocals(false);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Home"), 2);

    // The Scenario saved before the flag was added, with a flag of another group
    Scenario scenario = loadScenario(2);
    ASSERT_TRUE(scenario.flags.remove("speedLimiterEnabled"));
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("UPDATE scenario SET flags = ?2 WHERE scenario_id = ?1;")
                    .vars({ 2,
                            JsonUtil::variantToJsonText(scenario.flags)
                                    .replace("{", "{\"filterEnabled\":false,") })
                    .executeOk());

    conf().setSpeedLimiterEnabled(true);
    conf().setFilterLocals(true);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_TRUE(conf().speedLimiterEnabled()); // the current one
    ASSERT_FALSE(conf().filterLocals());
    ASSERT_TRUE(conf().filterEnabled()); // not of the Scenarios

    // Saved with all the flags on its leaving
    ASSERT_TRUE(m_confScenarioManager.switchScenario(Scenario::DefaultId));
    ASSERT_TRUE(loadScenario(2).flags.value("speedLimiterEnabled").toBool());
    ASSERT_FALSE(loadScenario(2).flags.contains("filterEnabled"));
}

TEST_F(ConfScenarioManagerTest, missingFlagEdited)
{
    conf().setSpeedLimiterEnabled(true);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Home"), 2);

    // The Scenario saved before the flag was added
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("UPDATE scenario SET flags = '{\"proxyEnabled\":true}'"
                         "  WHERE scenario_id = 2;")
                    .executeOk());

    // Not edited: the current one
    ASSERT_TRUE(loadScenario(2).flags.value("speedLimiterEnabled").toBool());
    conf().setSpeedLimiterEnabled(false);
    ASSERT_FALSE(loadScenario(2).flags.value("speedLimiterEnabled").toBool());

    // An edit of another field keeps the current one in the Scenario
    const Scenario original = loadScenario(2);
    Scenario scenario = original;
    scenario.notes = "Notes";
    ASSERT_TRUE(m_confScenarioManager.updateScenario(scenario, original));

    conf().setSpeedLimiterEnabled(true);
    ASSERT_FALSE(loadScenario(2).flags.value("speedLimiterEnabled").toBool());
    ASSERT_TRUE(loadScenario(2).flags.value("proxyEnabled").toBool());
}

TEST_F(ConfScenarioManagerTest, resetMissingScenario)
{
    ASSERT_EQ(addGroup(true), 1);
    ASSERT_EQ(addGroup(true), 2);
    const quint8 proxyId = addProxy();
    ASSERT_NO_FATAL_FAILURE(setupHomeValues(proxyId));

    conf().setScenarioId(9);
    ASSERT_TRUE(m_confManager.saveFlags());

    m_confScenarioManager.resetMissingScenario();
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);

    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);
    ASSERT_EQ(iniConf.scenarioId(), Scenario::DefaultId);

    // The current values stay
    ASSERT_NO_FATAL_FAILURE(checkHomeValues(proxyId));
}

TEST_F(ConfScenarioManagerTest, displayName)
{
    Scenario scenario = loadScenario(Scenario::DefaultId);
    ASSERT_TRUE(scenario.name.isEmpty());
    ASSERT_EQ(scenario.displayName(), "Default");

    scenario.name = "Home";
    ASSERT_EQ(scenario.displayName(), "Home");
}

TEST_F(ConfScenarioManagerTest, learntAppsDeletedWarning)
{
    Fort::ini().setAutoLearnSeconds(0);
    Fort::ini().setProgRemoveLearntApps(true);
    Fort::ini().saveAndClear();

    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Learn"), 2);

    conf().setFilterMode(FirewallConf::ModeAskToConnect);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Ask"), 3);

    // Not in the Auto-Learn
    ASSERT_TRUE(ScenariosController::learntAppsDeletedWarning(2).isEmpty());

    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());

    ASSERT_TRUE(ScenariosController::learntAppsDeletedWarning(2).isEmpty());
    ASSERT_FALSE(ScenariosController::learntAppsDeletedWarning(3).isEmpty());

    Fort::ini().setProgRemoveLearntApps(false);
    Fort::ini().saveAndClear();
    ASSERT_TRUE(ScenariosController::learntAppsDeletedWarning(3).isEmpty());
}

TEST_F(ConfScenarioManagerTest, learntAppsDeletedWarningByEdit)
{
    Fort::ini().setAutoLearnSeconds(0);
    Fort::ini().setProgRemoveLearntApps(true);
    Fort::ini().saveAndClear();

    const auto setFilterMode = [](Scenario &scenario, FirewallConf::FilterMode mode) {
        FirewallConf conf(scenario.flags);
        conf.setFilterMode(mode);
        scenario.flags = conf.scenarioFlags();
    };
    const auto isWarned = [](const Scenario &edited, const Scenario &original) {
        return !ScenariosController::learntAppsDeletedWarning(edited, original).isEmpty();
    };

    conf().setFilterMode(FirewallConf::ModeAskToConnect);
    ASSERT_TRUE(m_confManager.saveFlags());
    const Scenario askOriginal = loadScenario(Scenario::DefaultId);

    conf().setFilterMode(FirewallConf::ModeAutoLearn);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(addScenario("Learn"), 2);
    const Scenario original = loadScenario(Scenario::DefaultId);

    // Another field
    Scenario scenario = original;
    scenario.flags["filterLocals"] = !scenario.flags["filterLocals"].toBool();
    ASSERT_FALSE(isWarned(scenario, original));

    // The mode
    setFilterMode(scenario, FirewallConf::ModeBlockAll);
    ASSERT_TRUE(isWarned(scenario, original));

    // The mode isn't edited: the current one stays, changed since the original was loaded
    scenario = askOriginal;
    scenario.name = "Home";
    ASSERT_FALSE(isWarned(scenario, askOriginal));

    // An inactive one
    const Scenario inactiveOriginal = loadScenario(2);
    scenario = inactiveOriginal;
    setFilterMode(scenario, FirewallConf::ModeBlockAll);
    ASSERT_FALSE(isWarned(scenario, inactiveOriginal));

    // A new one
    scenario.scenarioId = 0;
    ASSERT_FALSE(isWarned(scenario, inactiveOriginal));
}

TEST_F(ConfScenarioManagerTest, listModel)
{
    ScenarioListModel model;
    model.setUp();

    const auto text = [&](int row, ScenarioListColumn column, int role = Qt::DisplayRole) {
        return model.data(model.index(row, int(column)), role).toString();
    };
    const auto groupsText = [&](int row) {
        return text(row, ScenarioListColumn::Groups, Qt::ToolTipRole);
    };

    ASSERT_EQ(model.rowCount(), 1);
    ASSERT_EQ(text(0, ScenarioListColumn::Name), "1) Default");
    ASSERT_EQ(text(0, ScenarioListColumn::DefaultProxy), "Off");

    const quint8 groupId = addGroup(/*enabled=*/true);
    const quint8 proxyId = addProxy();
    const quint8 scenarioId = addScenario("Home");
    ASSERT_EQ(model.rowCount(), 2);
    ASSERT_EQ(text(1, ScenarioListColumn::Name), "2) Home");
    ASSERT_EQ(groupsText(1), "Group");

    // The active Scenario's row follows the current settings
    conf().setFilterMode(FirewallConf::ModeBlockAll);
    conf().setBlockTrafficIndex(FirewallConf::BlockTrafficInet);
    conf().setDefaultProxy({ .proxyId = proxyId });
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_TRUE(m_confGroupManager.updateGroupEnabled(groupId, false));

    ASSERT_EQ(model.scenarioRowAt(0).filterMode, FirewallConf::ModeBlockAll);
    ASSERT_EQ(model.scenarioRowAt(0).blockTrafficIndex, FirewallConf::BlockTrafficInet);
    ASSERT_EQ(text(0, ScenarioListColumn::DefaultProxy), "Proxy (Proxy disabled)");
    ASSERT_EQ(groupsText(0), "");

    conf().setProxyEnabled(true);
    ASSERT_TRUE(m_confManager.saveFlags());
    ASSERT_EQ(text(0, ScenarioListColumn::DefaultProxy), "Proxy");

    ASSERT_NE(model.scenarioRowAt(1).filterMode, FirewallConf::ModeBlockAll);
    ASSERT_EQ(text(1, ScenarioListColumn::DefaultProxy), "Off");
    ASSERT_EQ(groupsText(1), "Group");

    ASSERT_TRUE(m_confProxyManager.deleteProxy(proxyId));
    ASSERT_EQ(text(0, ScenarioListColumn::DefaultProxy), "Off");

    ASSERT_TRUE(m_confScenarioManager.deleteScenario(scenarioId));
    ASSERT_EQ(model.rowCount(), 1);
}

TEST_F(ConfScenarioManagerTest, listModelActiveScenario)
{
    ScenarioListModel model;
    model.setUp();

    const auto isActive = [&](int row) {
        const auto index = model.index(row, int(ScenarioListColumn::Name));
        return model.data(index, Qt::ToolTipRole).toString().contains("Active Scenario");
    };

    ASSERT_EQ(model.activeScenarioName(), ""); // the only one

    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_TRUE(isActive(0));
    ASSERT_FALSE(isActive(1));
    ASSERT_EQ(model.activeScenarioName(), "Default");

    QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_GE(dataSpy.count(), 1);
    ASSERT_FALSE(isActive(0));
    ASSERT_TRUE(isActive(1));
    ASSERT_EQ(model.activeScenarioName(), "Home");

    // The imported DB, then the imported ini's active Scenario
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("DELETE FROM scenario WHERE scenario_id = 2;")
                    .executeOk());
    emit m_confManager.imported();
    ASSERT_EQ(model.rowCount(), 1);
    ASSERT_FALSE(isActive(0));

    dataSpy.clear();
    m_confScenarioManager.resetMissingScenario();
    ASSERT_GE(dataSpy.count(), 1);
    ASSERT_TRUE(isActive(0));
}

TEST_F(ConfScenarioManagerTest, rpcVarList)
{
    Scenario scenario = m_confScenarioManager.newScenario();
    scenario.scenarioId = 2;
    scenario.defaultProxy = { .allPrograms = true, .proxyId = 3 };
    scenario.groupsOnMask = 0x80000001u;
    scenario.name = "Home";
    scenario.notes = "Notes";

    const Scenario res = ConfScenarioManagerRpc::varListToScenario(
            ConfScenarioManagerRpc::scenarioToVarList(scenario));
    ASSERT_EQ(res.scenarioId, scenario.scenarioId);
    ASSERT_TRUE(res.isValuesEqual(scenario));
    ASSERT_EQ(res.name, scenario.name);
    ASSERT_EQ(res.notes, scenario.notes);
}

TEST_F(ConfScenarioManagerTest, rpcServer)
{
    Scenario scenario = m_confScenarioManager.newScenario();
    scenario.name = "Home";

    const ProcessCommandResult addResult = processRpc(Control::Rpc_ConfScenarioManager_addScenario,
            ConfScenarioManagerRpc::scenarioToVarList(scenario));
    ASSERT_TRUE(addResult.ok);
    ASSERT_EQ(addResult.args, QVariantList { 2 });

    // Only the edited fields are saved
    const Scenario original = loadScenario(2);
    scenario = original;
    scenario.notes = "Notes";
    ASSERT_TRUE(addGroup(true)); // turned on in all the Scenarios since the original's load

    const QVariantList updateArgs = {
        QVariant(ConfScenarioManagerRpc::scenarioToVarList(scenario)),
        QVariant(ConfScenarioManagerRpc::scenarioToVarList(original)),
    };
    ASSERT_TRUE(processRpc(Control::Rpc_ConfScenarioManager_updateScenario, updateArgs).ok);
    ASSERT_EQ(loadScenario(2).notes, "Notes");
    ASSERT_EQ(loadScenario(2).groupsOnMask, 1u);

    ASSERT_TRUE(processRpc(Control::Rpc_ConfScenarioManager_switchScenario, { 2 }).ok);
    ASSERT_EQ(conf().scenarioId(), 2);

    ASSERT_TRUE(processRpc(Control::Rpc_ConfScenarioManager_deleteScenario, { 2 }).ok);
    ASSERT_EQ(conf().scenarioId(), Scenario::DefaultId);
    ASSERT_FALSE(processRpc(Control::Rpc_ConfScenarioManager_deleteScenario, { 1 }).ok);
}

TEST_F(ConfScenarioManagerTest, rpcSignals)
{
    QSignalSpy addedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioAdded);
    QSignalSpy removedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioRemoved);
    QSignalSpy updatedSpy(&m_confScenarioManager, &ConfScenarioManager::scenarioUpdated);

    processRpc(Control::Rpc_ConfScenarioManager_scenarioAdded, {});
    processRpc(Control::Rpc_ConfScenarioManager_scenarioRemoved, { 2 });
    processRpc(Control::Rpc_ConfScenarioManager_scenarioUpdated, { 3 });

    ASSERT_EQ(addedSpy.size(), 1);
    ASSERT_EQ(removedSpy.size(), 1);
    ASSERT_EQ(removedSpy.at(0).at(0).toInt(), 2);
    ASSERT_EQ(updatedSpy.size(), 1);
    ASSERT_EQ(updatedSpy.at(0).at(0).toInt(), 3);
}
