#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/sqlitedb.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confrulemanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/group.h>
#include <conf/proxy.h>
#include <conf/zone.h>
#include <control/command/controlcommandgroup.h>
#include <control/command/controlcommandprog.h>
#include <control/command/controlcommandproxy.h>
#include <control/command/controlcommandrule.h>
#include <control/command/controlcommandzone.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

class ControlCommandListTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    static ProcessCommandResult process(const ControlCommandBase &command, const QVariantList &args,
            bool disableCmdLine = false);

    // The successful list's lines
    static QStringList list(const ControlCommandBase &command);

protected:
    QTemporaryDir m_dir;

    IocContainer m_ioc;

    IniFileSettings m_settings { m_dir.filePath("test.ini") };
    WindowManager m_windowManager;
    ConfManager m_confManager { m_dir.filePath("test.config") };
    ConfAppManager m_confAppManager;
    ConfGroupManager m_confGroupManager;
    ConfProxyManager m_confProxyManager;
    ConfRuleManager m_confRuleManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    ConfZoneManager m_confZoneManager;
    NiceMock<MockDriverManager> m_driverManager;
};

void ControlCommandListTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<WindowManager>(m_windowManager);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfGroupManager>(m_confGroupManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfRuleManager>(m_confRuleManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<DriverManager>(m_driverManager);

    m_confManager.setUp();
}

ProcessCommandResult ControlCommandListTest::process(
        const ControlCommandBase &command, const QVariantList &args, bool disableCmdLine)
{
    ProcessCommandResult r;
    r.disableCmdLine = disableCmdLine;
    r.ok = command.processCommand({ .args = args }, r);

    return r;
}

QStringList ControlCommandListTest::list(const ControlCommandBase &command)
{
    const ProcessCommandResult r = process(command, { "list" });

    EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();
    EXPECT_EQ(r.commandResult, Control::CommandResultNone);

    return r.errorMessage.split('\n', Qt::SkipEmptyParts);
}

TEST_F(ControlCommandListTest, disabled)
{
    const ProcessCommandResult r =
            process(ControlCommandProg(), { "list" }, /*disableCmdLine=*/true);

    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "Command line disabled");
}

TEST_F(ControlCommandListTest, prog)
{
    ASSERT_TRUE(list(ControlCommandProg()).isEmpty());

    App app;
    app.appOriginPath = "C:\\Test\\App1.exe";
    app.appPath = FileUtil::normalizePath(app.appOriginPath);
    app.filtersText = "tcp(443)";
    app.setAction(App::ActionAsk);
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    const QStringList lines = list(ControlCommandProg());
    ASSERT_EQ(lines.size(), 1);
    ASSERT_TRUE(lines[0].startsWith("acceptZones= action=ask "));
    ASSERT_TRUE(lines[0].contains(QString(" id=%1 ").arg(app.appId)));
    ASSERT_TRUE(lines[0].contains(" path=C:\\test\\app1.exe "));
    ASSERT_FALSE(lines[0].contains("443"));

    ASSERT_EQ(process(ControlCommandProg(), { "get", app.appOriginPath }).errorMessage, lines[0]);

    // The other actions need the path
    ASSERT_EQ(process(ControlCommandProg(), { "get" }).errorMessage, "<app-path> is empty");

    // The report's codes stay
    ASSERT_EQ(
            int(process(ControlCommandProg(), { "report", app.appOriginPath }).commandResult), 73);
}

TEST_F(ControlCommandListTest, rule)
{
    ASSERT_TRUE(list(ControlCommandRule()).isEmpty());

    // The driver has also an artificial Rule for the Global ones
    for (const auto ruleType : { Rule::AppRule, Rule::GlobalBeforeAppsRule }) {
        Rule rule;
        rule.ruleType = ruleType;
        rule.ruleName = QString("Rule %1").arg(int(ruleType));
        rule.notes = "Note";
        rule.ruleText = "tcp(443)";
        ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));
    }

    const QStringList lines = list(ControlCommandRule());
    ASSERT_EQ(lines.size(), 2);
    ASSERT_TRUE(lines[0].contains(" id=1 "));
    ASSERT_TRUE(lines[0].contains(" name=\"Rule 0\" notes=Note "));
    ASSERT_TRUE(lines[0].contains(" type=app"));
    ASSERT_TRUE(lines[1].contains(" type=global-before"));
    ASSERT_FALSE(lines[0].contains("443"));

    ASSERT_EQ(process(ControlCommandRule(), { "get", "Rule 0" }).errorMessage, lines[0]);

    // The report's codes stay
    ASSERT_EQ(int(process(ControlCommandRule(), { "report", "Rule 0" }).commandResult), 70);
}

TEST_F(ControlCommandListTest, proxy)
{
    ASSERT_TRUE(list(ControlCommandProxy()).isEmpty());

    for (const char *name : { "A", "B" }) {
        Proxy proxy;
        proxy.name = name;
        proxy.host = "127.0.0.1";
        proxy.port = 1080;
        proxy.userName = "user";
        proxy.password = "secret";
        ASSERT_TRUE(m_confProxyManager.addOrUpdateProxy(proxy));
    }

    Fort::conf().setDefaultProxyId(2);

    // Without the password
    const QString line = "acceptZones= default=%1 filterLocalhost=0 host=127.0.0.1 id=%2 name=%3"
                         " notes= port=1080 proxyDns=0 proxyIPv6=1 proxyLocals=0 proxyUdp=1"
                         " rejectZones= type=socks5 userName=user";

    ASSERT_EQ(list(ControlCommandProxy()),
            QStringList({ line.arg("0", "1", "A"), line.arg("1", "2", "B") }));

    ASSERT_EQ(process(ControlCommandProxy(), { "get", "2" }).errorMessage, line.arg("1", "2", "B"));

    for (const char *proxyId : { "3", "0", "A" }) {
        const ProcessCommandResult r = process(ControlCommandProxy(), { "get", proxyId });
        ASSERT_TRUE(r.ok) << proxyId;
        ASSERT_EQ(r.commandResult, Control::CommandResultError) << proxyId;
        ASSERT_EQ(r.errorMessage, "Proxy not found") << proxyId;
    }

    // The proxy id is required
    ASSERT_FALSE(process(ControlCommandProxy(), { "get" }).ok);
}

TEST_F(ControlCommandListTest, zone)
{
    ASSERT_TRUE(list(ControlCommandZone()).isEmpty());

    Zone zone;
    zone.zoneName = "My Zone";
    zone.sourceCode = "text";
    zone.enabled = false;
    zone.textInline = "10.0.0.1";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    // Without the text
    const QString line = "customUrl=0 enabled=0 formData= id=1 jsonFilter= name=\"My Zone\""
                         " source=text url=";

    ASSERT_EQ(list(ControlCommandZone()), QStringList(line));

    ASSERT_EQ(process(ControlCommandZone(), { "get", "1" }).errorMessage, line);

    for (const char *action : { "get", "del" }) {
        for (const char *zoneId : { "2", "0", "257", "A" }) {
            const ProcessCommandResult r = process(ControlCommandZone(), { action, zoneId });
            ASSERT_TRUE(r.ok) << action << zoneId;
            ASSERT_EQ(r.commandResult, Control::CommandResultError) << action << zoneId;
            ASSERT_EQ(r.errorMessage, "Zone not found") << action << zoneId;
        }
    }

    // The zone id is required
    ASSERT_FALSE(process(ControlCommandZone(), { "get" }).ok);
}

TEST_F(ControlCommandListTest, group)
{
    ASSERT_TRUE(list(ControlCommandGroup()).isEmpty());

    Group group;
    group.groupName = "Main";
    group.enabled = false;
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));

    ASSERT_EQ(list(ControlCommandGroup()),
            QStringList("enabled=0 exclusive=0 id=1 name=Main notes= period=0 periodEnabled=1"
                        " rule="));

    // The report's codes stay
    ASSERT_EQ(int(process(ControlCommandGroup(), { "report", "1" }).commandResult), 71);
}

// The UI client's DB of a running Service
TEST_F(ControlCommandListTest, readOnlyDb)
{
    App app;
    app.appOriginPath = app.appPath = "C:\\test\\app1.exe";
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    Rule rule;
    rule.ruleName = "Rule";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;
    ASSERT_TRUE(m_confProxyManager.addOrUpdateProxy(proxy));

    Zone zone;
    zone.zoneName = "Zone";
    zone.sourceCode = "text";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    Group group;
    group.groupName = "Group";
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));

    ConfManager clientConfManager(
            m_dir.filePath("test.config"), /*parent=*/nullptr, SqliteDb::OpenDefaultReadOnly);
    m_ioc.set<ConfManager>(clientConfManager);
    clientConfManager.setUp();
    ASSERT_TRUE(m_confAppManager.sqliteDb()->isReadOnly());

    ASSERT_EQ(list(ControlCommandProg()).size(), 1);
    ASSERT_EQ(list(ControlCommandRule()).size(), 1);
    ASSERT_EQ(list(ControlCommandProxy()).size(), 1);
    ASSERT_EQ(list(ControlCommandZone()).size(), 1);
    ASSERT_EQ(list(ControlCommandGroup()).size(), 1);

    m_ioc.set<ConfManager>(m_confManager);
}
