#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <functional>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfomanager.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confrulemanager.h>
#include <conf/confscenariomanager.h>
#include <conf/confspeedlimitmanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/group.h>
#include <conf/proxy.h>
#include <conf/scenario.h>
#include <conf/zone.h>
#include <control/command/controlcommandaddr.h>
#include <control/command/controlcommandbackup.h>
#include <control/command/controlcommandblock.h>
#include <control/command/controlcommandconf.h>
#include <control/command/controlcommandfilter.h>
#include <control/command/controlcommandfiltermode.h>
#include <control/command/controlcommandgroup.h>
#include <control/command/controlcommandperiod.h>
#include <control/command/controlcommandprog.h>
#include <control/command/controlcommandproxy.h>
#include <control/command/controlcommandrule.h>
#include <control/command/controlcommandscenario.h>
#include <control/command/controlcommandsimulate.h>
#include <control/command/controlcommandui.h>
#include <control/command/controlcommandutil.h>
#include <control/command/controlcommandwindow.h>
#include <control/command/controlcommandzone.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/zonelistmodel.h>
#include <proxy/proxymanager.h>
#include <stat/statmanager.h>
#include <task/taskmanager.h>
#include <task/taskzonedownloader.h>
#include <user/usersettings.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

class ControlCommandListTest : public Test
{
protected:
    // No GUI in the tests: a failed import shows an error box and the closed windows again
    class NoGuiWindowManager : public WindowManager
    {
    public:
        void initialize() override { }
        bool isPasswordDialogOpen() const override { return passwordDialogOpen; }
        bool isCommandDialogOpen() const override { return commandDialogOpen; }
        bool checkPassword(WindowCode /*code*/) override
        {
            return onCheckPassword ? onCheckPassword() : !Fort::settings()->hasPassword();
        }
        bool confirmCommand(const QString &commandText) override
        {
            confirmedTexts.append(commandText);
            return onConfirmCommand && onConfirmCommand();
        }
        void closePasswordDialog() override { ++closedDialogs; }
        void closeCommandDialog() override { ++closedCommandDialogs; }
        void showErrorBox(
                const QString & /*text*/, const QString & /*title*/, QWidget * /*parent*/) override
        {
        }

        bool passwordDialogOpen = false;
        bool commandDialogOpen = false;
        int closedDialogs = 0;
        int closedCommandDialogs = 0;
        QStringList confirmedTexts;
        std::function<bool()> onCheckPassword;
        std::function<bool()> onConfirmCommand;
    };

    // Test interface
    void SetUp() override;

    static ProcessCommandResult process(
            const ControlCommandBase &command, const QVariantList &args);

    // The successful list's lines
    static QStringList list(const ControlCommandBase &command);

    // The successful JSON result of the command
    static QJsonDocument json(const ControlCommandBase &command, const QVariantList &args);

protected:
    QTemporaryDir m_dir;

    IocContainer m_ioc;

    AppInfoManager m_appInfoManager { ":memory:" };
    AppInfoCache m_appInfoCache;
    IniFileSettings m_settings { m_dir.filePath("test.ini") };
    NoGuiWindowManager m_windowManager;
    ConfManager m_confManager { m_dir.filePath("test.config") };
    ConfAppManager m_confAppManager;
    ConfBindManager m_confBindManager;
    ConfGroupManager m_confGroupManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfRuleManager m_confRuleManager;
    ConfScenarioManager m_confScenarioManager;
    ConfSpeedLimitManager m_confSpeedLimitManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    ConfZoneManager m_confZoneManager;
    ZoneListModel m_zoneListModel;
    TaskManager m_taskManager;
    NiceMock<MockDriverManager> m_driverManager;
};

void ControlCommandListTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<AppInfoManager>(m_appInfoManager);
    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<WindowManager>(m_windowManager);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfBindManager>(m_confBindManager);
    m_ioc.set<ConfGroupManager>(m_confGroupManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfRuleManager>(m_confRuleManager);
    m_ioc.set<ConfScenarioManager>(m_confScenarioManager);
    m_ioc.set<ConfSpeedLimitManager>(m_confSpeedLimitManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<ZoneListModel>(m_zoneListModel);
    m_ioc.set<TaskManager>(m_taskManager);
    m_ioc.set<DriverManager>(m_driverManager);

    m_appInfoManager.setUp();
    m_confManager.setUp();
}

ProcessCommandResult ControlCommandListTest::process(
        const ControlCommandBase &command, const QVariantList &args)
{
    ProcessCommandResult r;
    r.ok = command.checkArgs(args, r) && command.processCommand({ .args = args }, r);

    return r;
}

QStringList ControlCommandListTest::list(const ControlCommandBase &command)
{
    const ProcessCommandResult r = process(command, { "list" });

    EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();
    EXPECT_EQ(r.commandResult, Control::CommandResultNone);

    return r.errorMessage.split('\n', Qt::SkipEmptyParts);
}

QJsonDocument ControlCommandListTest::json(
        const ControlCommandBase &command, const QVariantList &args)
{
    ProcessCommandResult r;
    r.isJson = true;

    EXPECT_TRUE(command.supportsJson());
    EXPECT_TRUE(command.processCommand({ .args = args }, r)) << r.errorMessage.toStdString();

    return QJsonDocument::fromJson(r.errorMessage.toUtf8());
}

TEST_F(ControlCommandListTest, supportsJson)
{
    ASSERT_TRUE(ControlCommandProg().supportsJson());
    ASSERT_TRUE(ControlCommandBackup().supportsJson());
    ASSERT_FALSE(ControlCommandUi().supportsJson());
    ASSERT_FALSE(ControlCommandWindow().supportsJson());
}

TEST_F(ControlCommandListTest, jsonReport)
{
    const auto checkReport = [](const ControlCommandBase &command, const QVariantList &args,
                                     const QString &value, int exitCode) {
        // The exit code stays for the text
        const ProcessCommandResult r = process(command, args);
        ASSERT_EQ(r.errorMessage, value);
        ASSERT_EQ(int(r.commandResult), exitCode);

        ASSERT_EQ(json(command, args).object(), QJsonObject({ { "value", value } }));
    };

    checkReport(ControlCommandFilter(), { "report" }, "on", 70);
    checkReport(ControlCommandFilterMode(), { "report" }, "block", 72);
    checkReport(ControlCommandBlock(), { "report" }, "no", 70);

    ASSERT_TRUE(process(ControlCommandProg(), { "block", "C:\\a.exe" }).ok);
    checkReport(ControlCommandProg(), { "report", "C:\\a.exe" }, "block", 71);

    ASSERT_TRUE(process(ControlCommandRule(), { "add", "Rule", "tcp(80)", "enabled=0" }).ok);
    checkReport(ControlCommandRule(), { "report", "Rule" }, "off", 71);

    ASSERT_TRUE(process(ControlCommandGroup(), { "add", "Group" }).ok);
    checkReport(ControlCommandGroup(), { "report", "1" }, "on", 70);

    for (const char *name : { "A", "B", "C" }) {
        Zone zone;
        zone.zoneName = name;
        zone.sourceCode = "text";
        ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
    }

    ASSERT_TRUE(process(ControlCommandAddr(), { "set-zones", "local-net", "1,3" }).ok);
    ASSERT_EQ(process(ControlCommandAddr(), { "get-zones", "local-net" }).errorMessage, "1,3");
    ASSERT_EQ(json(ControlCommandAddr(), { "get-zones", "local-net" }).object(),
            QJsonObject({ { "zones", QJsonArray { 1, 3 } } }));
}

TEST_F(ControlCommandListTest, jsonAdded)
{
    const auto checkAdded = [](const ControlCommandBase &command, const QVariantList &args) {
        ASSERT_EQ(json(command, args).object(), QJsonObject({ { "ok", true }, { "id", 1 } }));
    };

    m_zoneListModel.setUp();

    checkAdded(ControlCommandRule(), { "add", "Rule", "tcp(80)" });
    checkAdded(ControlCommandGroup(), { "add", "Group" });
    checkAdded(ControlCommandZone(), { "add", "Zone", "1.1.1.1" });
    checkAdded(ControlCommandPeriod(), { "add", "Period", "1-5/09:00-18:00" });
    checkAdded(ControlCommandProxy(), { "add", "Proxy", "127.0.0.1", "1080" });

    ASSERT_EQ(json(ControlCommandScenario(), { "add", "Scenario" }).object()["id"].toInt(), 2);
}

// The {"ok":true} is made by the client
TEST_F(ControlCommandListTest, jsonChangedNoOutput)
{
    ProcessCommandResult r;
    r.isJson = true;

    ASSERT_TRUE(ControlCommandProg().processCommand(
            { .args = QVariantList { "allow", "C:\\a.exe" } }, r));
    ASSERT_TRUE(r.errorMessage.isEmpty());
}

TEST_F(ControlCommandListTest, json)
{
    ASSERT_EQ(json(ControlCommandProg(), { "list" }).toJson(QJsonDocument::Compact), "[]");

    Rule rule;
    rule.ruleName = "Rule";
    rule.ruleText = "tcp(443)";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));

    App app;
    app.appOriginPath = app.appPath = "C:\\test\\app1.exe";
    app.filtersText = "tcp(80)\nudp(53)";
    app.ruleSet = { rule.ruleId };
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    const QJsonObject appObject = json(ControlCommandProg(), { "get", app.appPath }).object();
    ASSERT_EQ(appObject["id"].toInt(), app.appId);
    ASSERT_EQ(appObject["filters"].toString(), app.filtersText);
    ASSERT_EQ(appObject["rules"].toArray(), QJsonArray { int(rule.ruleId) });
    ASSERT_TRUE(appObject["parked"].isBool());
    ASSERT_TRUE(appObject["inLimit"].isDouble());
    ASSERT_TRUE(appObject["proxy"].isDouble());
    ASSERT_TRUE(appObject["groups"].isArray());
    ASSERT_EQ(json(ControlCommandProg(), { "list" }).array(), QJsonArray { appObject });

    const QJsonObject ruleObject = json(ControlCommandRule(), { "get", "Rule" }).object();
    ASSERT_EQ(ruleObject["text"].toString(), rule.ruleText);
    ASSERT_TRUE(ruleObject["period"].isDouble());
    ASSERT_EQ(json(ControlCommandRule(), { "list" }).array(), QJsonArray { ruleObject });

    Zone zone;
    zone.zoneName = "Zone";
    zone.sourceCode = "text";
    zone.textInline = "10.0.0.1\n";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
    m_zoneListModel.setUp();

    const QJsonObject zoneObject = json(ControlCommandZone(), { "get", "1" }).object();
    ASSERT_EQ(zoneObject["text"].toString(), zone.textInline);
    ASSERT_EQ(zoneObject["addressCount"].toInt(), 0);
    ASSERT_EQ(zoneObject["lastRun"].toInt(-1), 0);
    ASSERT_EQ(zoneObject["lastSuccess"].toInt(-1), 0);
    ASSERT_EQ(json(ControlCommandZone(), { "list" }).array(), QJsonArray { zoneObject });

    // The text of a URL's Zone isn't used
    zone.sourceCode = "tasix";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
    ASSERT_FALSE(json(ControlCommandZone(), { "get", "1" }).object().contains("text"));
}

// The active Scenario is changed by its switch only
TEST_F(ControlCommandListTest, confScenarioId)
{
    const ControlCommandConf command;

    const auto &conf = Fort::conf();

    Scenario scenario = m_confScenarioManager.newScenario();
    scenario.name = "Home";
    ASSERT_TRUE(m_confScenarioManager.addScenario(scenario));
    ASSERT_TRUE(m_confScenarioManager.switchScenario(scenario.scenarioId));
    ASSERT_EQ(json(command, { "get" }).object()["scenarioId"].toInt(), 2);

    // Nothing is set with the rejected key
    const ProcessCommandResult r = process(command, { "set", "stealthMode=1", "scenarioId=1" });
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "Invalid field: scenarioId=1");
    ASSERT_FALSE(conf.stealthMode());
    ASSERT_EQ(conf.scenarioId(), 2);

    ASSERT_TRUE(process(command, { "set", "stealthMode=1" }).ok);
    ASSERT_TRUE(conf.stealthMode());
    ASSERT_EQ(conf.scenarioId(), 2);

    // The client's stale one
    FirewallConf clientConf;
    clientConf.copyFlags(conf);
    clientConf.setStealthMode(false);
    clientConf.setScenarioId(Scenario::DefaultId);
    clientConf.resetEdited();
    clientConf.setFlagsEdited(FirewallConf::AllFlagGroups);

    ASSERT_TRUE(m_confManager.saveVariant(clientConf.toVariant(Fort::ini(), /*onlyEdited=*/true)));
    ASSERT_FALSE(conf.stealthMode());
    ASSERT_EQ(conf.scenarioId(), 2);

    FirewallConf iniConf;
    m_settings.readConfIni(iniConf);
    ASSERT_FALSE(iniConf.stealthMode());
    ASSERT_EQ(iniConf.scenarioId(), 2);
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

// The place is in the file's text
TEST_F(ControlCommandListTest, progFiltersError)
{
    const ControlCommandProg command;

    ASSERT_TRUE(process(command, { "block", "C:\\a.exe" }).ok);

    ProcessCommandResult r =
            process(command, { "set-filters", "C:\\a.exe", "\n  # comment\n  prto(tcp)\n" });
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "Line 3, column 3: Bad filter name: prto");

    ASSERT_TRUE(process(command, { "set-filters", "C:\\a.exe", "\n  tcp(80)\n" }).ok);

    r = process(command, { "get-filters", "C:\\a.exe", "file" });
    ASSERT_EQ(r.errorMessage, "tcp(80)");
}

TEST_F(ControlCommandListTest, addrTextError)
{
    const ProcessCommandResult r =
            process(ControlCommandAddr(), { "set-text", "allow-inet", "1.1.1.1\nbad" });
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorCode, Control::ErrorInvalidArgument);
    ASSERT_TRUE(r.errorMessage.startsWith("Allow Addresses: Error at line 2: "))
            << r.errorMessage.toStdString();
}

TEST_F(ControlCommandListTest, progOfSeveralPaths)
{
    const QString firstPath = "C:\\Test\\Multi1.exe";
    const QString paths = firstPath + "\nC:\\Test\\Multi2.exe";

    ASSERT_TRUE(process(ControlCommandProg(), { "allow", paths }).ok);

    // All paths have effect only in a wildcard program
    const App app = m_confAppManager.appByPath(firstPath);
    ASSERT_TRUE(app.isValid());
    ASSERT_TRUE(app.isWildcard);
    ASSERT_EQ(app.appOriginPath, paths);
    ASSERT_EQ(app.appPath, "C:\\test\\multi1.exe");

    const QJsonObject appObject = json(ControlCommandProg(), { "get", paths }).object();
    ASSERT_EQ(appObject["id"].toInt(), app.appId);
    ASSERT_EQ(appObject["path"].toString(), "C:\\test\\multi1.exe\nc:\\test\\multi2.exe");
    ASSERT_EQ(json(ControlCommandProg(), { "get", firstPath }).object(), appObject);
    ASSERT_EQ(json(ControlCommandProg(), { "list" }).array(), QJsonArray { appObject });

    const QStringList lines = list(ControlCommandProg());
    ASSERT_EQ(lines.size(), 1);
    ASSERT_TRUE(lines[0].contains(" path=C:\\test\\multi1.exe "));
    ASSERT_FALSE(lines[0].contains("multi2"));

    // The same first path is the same program: only the action is changed
    ASSERT_TRUE(process(ControlCommandProg(), { "block", firstPath }).ok);
    ASSERT_TRUE(m_confAppManager.appById(app.appId).blocked);

    ASSERT_TRUE(process(ControlCommandProg(), { "allow", paths }).ok);
    ASSERT_FALSE(m_confAppManager.appById(app.appId).blocked);
    ASSERT_EQ(list(ControlCommandProg()).size(), 1);

    ASSERT_TRUE(process(ControlCommandProg(), { "del", paths }).ok);
    ASSERT_TRUE(list(ControlCommandProg()).isEmpty());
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

    for (const char *action : { "get", "report", "on", "del" }) {
        const ProcessCommandResult r = process(ControlCommandRule(), { action, "Rule" });

        ASSERT_FALSE(r.ok) << action;
        ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << action;
    }

    Rule rule;
    rule.ruleName = "Rule 0";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));

    for (const char *action : { "get", "report", "on", "del" }) {
        const ProcessCommandResult r = process(ControlCommandRule(), { action, "Rule 0" });

        ASSERT_FALSE(r.ok) << action;
        ASSERT_EQ(r.errorCode, Control::ErrorAmbiguous) << action;
    }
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

    Fort::conf().setDefaultProxy({ .proxyId = 2 });

    // Without the password
    const QString line =
            "acceptZones= allPrograms=0 default=%1 filterLocalhost=0 host=127.0.0.1 id=%2 name=%3"
            " notes= port=1080 proxyDns=0 proxyIPv6=1 proxyLocals=0 proxyUdp=1"
            " rejectZones= type=socks5 userName=user";

    ASSERT_EQ(list(ControlCommandProxy()),
            QStringList({ line.arg("0", "1", "A"), line.arg("1", "2", "B") }));

    ASSERT_EQ(process(ControlCommandProxy(), { "get", "2" }).errorMessage, line.arg("1", "2", "B"));

    const QJsonObject proxyObject = json(ControlCommandProxy(), { "get", "2" }).object();
    ASSERT_EQ(proxyObject["userName"].toString(), "user");
    ASSERT_EQ(proxyObject["port"].toInt(), 1080);
    ASSERT_FALSE(proxyObject.contains("password"));

    for (const char *proxyId : { "3", "0", "C" }) {
        const ProcessCommandResult r = process(ControlCommandProxy(), { "get", proxyId });
        ASSERT_FALSE(r.ok) << proxyId;
        ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << proxyId;
        ASSERT_EQ(r.errorMessage, QString("Proxy not found: ") + proxyId) << proxyId;
    }

    // The proxy id is required
    ASSERT_FALSE(process(ControlCommandProxy(), { "get" }).ok);

    // The default Proxy of all programs
    const auto &conf = Fort::conf();

    ASSERT_TRUE(process(ControlCommandProxy(), { "default", "1", "allPrograms=1" }).ok);
    ASSERT_EQ(conf.defaultProxy(), DefaultProxy({ .allPrograms = true, .proxyId = 1 }));
    ASSERT_TRUE(json(ControlCommandProxy(), { "get", "1" }).object()["allPrograms"].toBool());
    ASSERT_FALSE(json(ControlCommandProxy(), { "get", "2" }).object()["allPrograms"].toBool());

    // ... stays without the key
    ASSERT_TRUE(process(ControlCommandProxy(), { "default", "2" }).ok);
    ASSERT_EQ(conf.defaultProxy(), DefaultProxy({ .allPrograms = true, .proxyId = 2 }));

    ASSERT_TRUE(process(ControlCommandProxy(), { "default", "off", "allPrograms=0" }).ok);
    ASSERT_EQ(conf.defaultProxy(), DefaultProxy());

    ASSERT_FALSE(process(ControlCommandProxy(), { "default", "1", "unknown=1" }).ok);
    ASSERT_EQ(conf.defaultProxy(), DefaultProxy());
}

TEST_F(ControlCommandListTest, proxyReport)
{
    class TestProxyManager : public ProxyManager
    {
    public:
        using ProxyManager::setStatus;
    };

    const ControlCommandProxy command;

    TestProxyManager proxyManager;
    m_ioc.set<ProxyManager>(proxyManager);

    const struct
    {
        ProxyRelayStatus status;
        const char *text;
        const char *value;
        const char *notListening;
    } tests[] = {
        { {}, "stopped", "stopped", "" },
        { { .errorMessage = "Error" }, "error\nError", "error", "" },
        { { .relayPorts = { .tcp_port4 = 1, .tcp_port6 = 2, .udp_port4 = 3, .udp_port6 = 4 } },
                "running", "running", "" },
        { { .relayPorts = { .tcp_port4 = 1, .udp_port4 = 3, .udp_port6 = 4 } },
                "running-with-errors\nnot listening: TCP IPv6", "running-with-errors", "TCP IPv6" },
    };

    for (const auto &test : tests) {
        proxyManager.setStatus(test.status);

        ASSERT_EQ(process(command, { "report" }).errorMessage, test.text);

        const QJsonObject object = json(command, { "report" }).object();
        ASSERT_EQ(object["value"].toString(), test.value);
        ASSERT_EQ(object["notListening"].toString("-"), test.notListening) << test.value;
    }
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
            ASSERT_FALSE(r.ok) << action << zoneId;
            ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << action << zoneId;
            ASSERT_EQ(r.errorMessage, QString("Zone not found: ") + zoneId) << action << zoneId;
        }
    }

    // The zone id is required
    ASSERT_FALSE(process(ControlCommandZone(), { "get" }).ok);
}

TEST_F(ControlCommandListTest, zoneText)
{
    // The cache's folder is relative to the current one
    const QString currentPath = QDir::currentPath();
    const auto currentPathGuard = qScopeGuard([&] { QDir::setCurrent(currentPath); });
    ASSERT_TRUE(QDir::setCurrent(m_dir.path()));
    ASSERT_TRUE(FileUtil::makePath("zones/"));

    m_zoneListModel.setUp();

    const auto getText = [](int zoneId) {
        return process(ControlCommandZone(), { "get-text", zoneId, "zone.txt" });
    };

    // The inline text as is
    Zone zone;
    zone.zoneName = "Inline";
    zone.sourceCode = "text";
    zone.textInline = "# Comment\n10.0.0.1\n";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
    ASSERT_EQ(getText(zone.zoneId).errorMessage, zone.textInline);

    // The addresses of a URL: the inline text isn't used
    Zone urlZone;
    urlZone.zoneName = "URL";
    urlZone.sourceCode = "tasix";
    urlZone.textInline = "10.0.0.1";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(urlZone));

    ProcessCommandResult r = getText(urlZone.zoneId);
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "The Zone's addresses aren't loaded");

    TaskZoneDownloader worker;
    worker.setZoneId(urlZone.zoneId);
    worker.setCachePath("zones/");
    ASSERT_TRUE(worker.storeAddresses({ u"10.0.0.2", u"10.0.0.4" }));

    // The file being rewritten isn't removed
    ASSERT_FALSE(getText(urlZone.zoneId).ok);
    ASSERT_TRUE(FileUtil::fileExists(worker.cacheFileBinPath()));

    urlZone.binChecksum = worker.binChecksum();
    ASSERT_TRUE(m_confZoneManager.updateZoneResult(urlZone));

    r = getText(urlZone.zoneId);
    ASSERT_TRUE(r.ok);
    ASSERT_EQ(r.errorMessage.split('\n', Qt::SkipEmptyParts),
            QStringList({ "10.0.0.2", "10.0.0.4" }));

    r = getText(3);
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorCode, Control::ErrorNotFound);

    // The file path is required
    ASSERT_FALSE(process(ControlCommandZone(), { "get-text", "1" }).ok);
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

TEST_F(ControlCommandListTest, scenario)
{
    const ControlCommandScenario command;

    auto &conf = Fort::conf();
    conf.setFilterMode(FirewallConf::ModeAskToConnect);
    conf.setSpeedLimiterEnabled(true);

    Group group;
    group.groupName = "Main";
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));

    // The current values
    const QString line = "active=%1 allPrograms=0 block=%2 filterLocalNet=0 filterLocals=0"
                         " filterMode=ask groups=1 id=%3 name=%4 notes= proxy=0 proxyEnabled=0"
                         " speedLimiterEnabled=1";
    const QString defaultLine = line.arg("1", "no", "1", "Default");

    ASSERT_EQ(list(command), QStringList(defaultLine));
    ASSERT_EQ(process(command, { "report" }).errorMessage, defaultLine);

    // Add a copy of the current values with the edited ones
    const ProcessCommandResult addResult = process(command, { "add", "Public", "block=lan" });
    ASSERT_TRUE(addResult.ok) << addResult.errorMessage.toStdString();
    ASSERT_EQ(addResult.errorMessage, "2");
    ASSERT_EQ(list(command), QStringList({ defaultLine, line.arg("0", "lan", "2", "Public") }));
    ASSERT_EQ(conf.blockTrafficIndex(), FirewallConf::BlockTrafficNone);

    ASSERT_TRUE(process(command, { "switch", "2" }).ok);
    ASSERT_EQ(conf.blockTrafficIndex(), FirewallConf::BlockTrafficLan);

    const QJsonObject object = json(command, { "report" }).object();
    ASSERT_EQ(object["id"].toInt(), 2);
    ASSERT_TRUE(object["active"].toBool());
    ASSERT_EQ(object["groups"].toArray(), QJsonArray { 1 });
    ASSERT_EQ(json(command, { "list" }).array().at(1).toObject(), object);

    // The active one is deleted: the default one gets active
    ASSERT_TRUE(process(command, { "del", "2" }).ok);
    ASSERT_EQ(list(command), QStringList(defaultLine));
    ASSERT_EQ(conf.blockTrafficIndex(), FirewallConf::BlockTrafficNone);
}

TEST_F(ControlCommandListTest, scenarioSet)
{
    const ControlCommandScenario command;

    ASSERT_TRUE(process(command, { "add", "Public" }).ok);

    for (const char *groupName : { "Main", "Games", "Work" }) {
        Group group;
        group.groupName = groupName;
        ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));
    }

    Proxy proxy;
    proxy.name = "Proxy";
    proxy.host = "127.0.0.1";
    proxy.port = 1080;
    ASSERT_TRUE(m_confProxyManager.addOrUpdateProxy(proxy));

    ASSERT_TRUE(process(command,
            { "set", "2", "filterMode=allow", "block=inet", "filterLocals=1", "filterLocalNet=1",
                    "speedLimiterEnabled=0", "proxyEnabled=1", "proxy=1", "allPrograms=1",
                    "groups=1,3", "name=Cafe", "notes=N" })
                    .ok);
    ASSERT_EQ(list(command).value(1),
            "active=0 allPrograms=1 block=inet filterLocalNet=1 filterLocals=1 filterMode=allow"
            " groups=1,3 id=2 name=Cafe notes=N proxy=1 proxyEnabled=1 speedLimiterEnabled=0");

    // The shown name isn't saved with other fields
    Scenario scenario;
    ASSERT_TRUE(process(command, { "set", "1", "notes=N" }).ok);
    ASSERT_TRUE(m_confScenarioManager.loadScenarioById(scenario, 1));
    ASSERT_TRUE(scenario.name.isEmpty());

    // The flags missing in the Scenario are the current ones
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("UPDATE scenario SET flags = '{\"proxyEnabled\":true}'"
                         "  WHERE scenario_id = 2;")
                    .executeOk());
    ASSERT_TRUE(process(command, { "set", "2", "filterLocals=1" }).ok);
    ASSERT_TRUE(m_confScenarioManager.loadScenarioById(scenario, 2));
    QVariantMap flags = Fort::conf().scenarioFlags();
    flags["filterLocals"] = true;
    flags["proxyEnabled"] = true;
    ASSERT_EQ(scenario.flags, flags);
}

TEST_F(ControlCommandListTest, scenarioErrors)
{
    const ControlCommandScenario command;

    ASSERT_TRUE(process(command, { "add", "Public" }).ok);

    const QStringList lines = list(command);

    // Not in the DB; 257 isn't cut to 1
    for (const char *scenarioId : { "3", "0", "257", "A" }) {
        for (const QVariantList &args : { QVariantList { "switch", scenarioId },
                     { "del", scenarioId }, { "set", scenarioId, "notes=N" } }) {
            const ProcessCommandResult r = process(command, args);
            ASSERT_FALSE(r.ok) << scenarioId;
            ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << scenarioId;
            ASSERT_EQ(r.errorMessage, QString("Scenario not found: ") + scenarioId) << scenarioId;
        }
    }

    for (const QVariantList &args : { QVariantList {}, { "off" }, { "switch" }, { "set", "2" },
                 { "add" }, { "add", "" }, { "del", "1" }, { "set", "2", "name=" },
                 { "set", "2", "filterMode=no" }, { "set", "2", "block=ask" },
                 { "set", "2", "proxy=1" }, { "set", "2", "groups=33" }, { "set", "2", "id=3" } }) {
        const ProcessCommandResult r = process(command, args);
        ASSERT_FALSE(r.ok) << args.value(2).toString().toStdString();
        ASSERT_FALSE(r.errorMessage.isEmpty());
    }

    // One of the Groups is missing
    Group group;
    group.groupName = "Main";
    group.enabled = false;
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));

    for (const QVariantList &args :
            { QVariantList { "set", "2", "groups=1,2" }, { "add", "Work", "groups=1,2" } }) {
        const ProcessCommandResult r = process(command, args);
        ASSERT_FALSE(r.ok);
        ASSERT_EQ(r.errorMessage, "Group not found: 2");
    }

    ASSERT_EQ(list(command), lines);
}

TEST_F(ControlCommandListTest, backupClientPath)
{
    class BackupCommand : public ControlCommandBackup
    {
    public:
        using ControlCommandBackup::prepareClientArgs;
    };

    ProcessCommandResult r;

    QVariantList args { "export", "my backup" };
    ASSERT_TRUE(BackupCommand().prepareClientArgs(args, r));
    ASSERT_EQ(args.value(1).toString(), QDir::current().absoluteFilePath("my backup"));

    // An absolute path as is
    args = { "import", m_dir.path() };
    ASSERT_TRUE(BackupCommand().prepareClientArgs(args, r));
    ASSERT_EQ(args.value(1).toString(), m_dir.path());

    // The folder is required
    for (const QVariantList &badArgs :
            { QVariantList { "export" }, { "import", "" }, { "A", "B" } }) {
        args = badArgs;
        ASSERT_FALSE(BackupCommand().prepareClientArgs(args, r));
        ASSERT_FALSE(process(ControlCommandBackup(), badArgs).ok);
    }
}

TEST_F(ControlCommandListTest, clientFileNotFound)
{
    const QString filePath = QDir(m_dir.path()).absoluteFilePath("missing.txt");

    ProcessCommandResult r;
    QVariantList args = { "set-filters", "C:\\a.exe", filePath };

    ASSERT_FALSE(ControlCommandUtil::readClientFileArg(args, r));
    ASSERT_EQ(r.errorCode, Control::ErrorNotFound);
    ASSERT_EQ(r.errorMessage, "File not found: " + filePath);
}

TEST_F(ControlCommandListTest, clientAppPath)
{
    class ProgCommand : public ControlCommandProg
    {
    public:
        using ControlCommandProg::prepareClientArgs;
    };

    class SimulateCommand : public ControlCommandSimulate
    {
    public:
        using ControlCommandSimulate::prepareClientArgs;
    };

    ProcessCommandResult r;

    // Not of a network drive, or without the path
    for (const QVariantList &progArgs : { QVariantList { "block", R"(C:\a.exe)" },
                 { "del", R"(C:\a.exe)" }, { "block" }, { "report" }, {} }) {
        QVariantList args = progArgs;
        ASSERT_TRUE(ProgCommand().prepareClientArgs(args, r));
        ASSERT_EQ(args, progArgs);
    }

    for (const QVariantList &simArgs :
            { QVariantList { R"(C:\a.exe)", "1.1.1.1", R"(inherit=C:\b.exe)", "port=80" },
                    { R"(C:\a.exe)" }, {} }) {
        QVariantList args = simArgs;
        ASSERT_TRUE(SimulateCommand().prepareClientArgs(args, r));
        ASSERT_EQ(args, simArgs);
    }
}

TEST_F(ControlCommandListTest, clientAppFileWarning)
{
    class ProgCommand : public ControlCommandProg
    {
    public:
        using ControlCommandProg::prepareClientArgs;
    };

    const auto warnings = [](const char *action, const QString &appPath) {
        ProcessCommandResult r;
        QVariantList args { action, appPath };
        EXPECT_TRUE(ProgCommand().prepareClientArgs(args, r));
        return r.warnings;
    };

    const QString missingPath = QDir::toNativeSeparators(m_dir.filePath("missing.exe"));

    for (const char *action : { "allow", "block", "kill", "ask" }) {
        ASSERT_EQ(warnings(action, missingPath), QStringList { "File not found: " + missingPath });
    }

    // Of the saved programs
    ASSERT_TRUE(warnings("del", missingPath).isEmpty());

    // An existing file and not the files' paths
    for (const QString &appPath : { QCoreApplication::applicationFilePath(), QString("System"),
                 QString(R"(\SvcHost\Dnscache)"), missingPath + '*',
                 missingPath + '\n' + missingPath, QString() }) {
        ASSERT_TRUE(warnings("allow", appPath).isEmpty()) << appPath.toStdString();
    }
}

TEST_F(ControlCommandListTest, backupNeedsWindows)
{
    // The service has no User Ini
    for (const char *action : { "export", "import" }) {
        ASSERT_TRUE(ControlCommandBackup().needsWindows({ action, m_dir.path() })) << action;
    }
}

class ControlCommandBackupTest : public ControlCommandListTest
{
protected:
    class UserFileSettings : public UserSettings
    {
    public:
        explicit UserFileSettings(const QString &filePath) { setupIni(filePath); }
    };

    void SetUp() override;

    bool process(const char *action) const;

    bool spoilBackupFile(const char *fileName) const;
    // The root page of the programs' table only: the DB's header and schema stay
    bool spoilBackupPage(const char *fileName) const;

    bool setTraffic(int bytes);
    int traffic();

    // A program of the options
    bool addApp();
    int appCount() const { return list(ControlCommandProg()).size(); }

protected:
    int m_closeCount = 0; // of the windows

    const QString m_backupPath = m_dir.filePath("backup/");

    UserFileSettings m_userSettings { m_dir.filePath("test.user.ini") };
    StatManager m_statManager { m_dir.filePath("test.stat") };
};

void ControlCommandBackupTest::SetUp()
{
    ControlCommandListTest::SetUp();

    m_ioc.set<UserSettings>(m_userSettings);
    m_ioc.set<StatManager>(m_statManager);

    m_statManager.setUp();

    // The exported files
    ASSERT_TRUE(FileUtil::writeFileData(m_settings.filePath(), "[base]\n"));
    ASSERT_TRUE(FileUtil::writeFileData(m_userSettings.filePath(), "[base]\n"));

    QObject::connect(&m_windowManager, &WindowManager::aboutToCloseAllWindows, &m_windowManager,
            [&] { ++m_closeCount; });
}

bool ControlCommandBackupTest::process(const char *action) const
{
    const ProcessCommandResult r =
            ControlCommandListTest::process(ControlCommandBackup(), { action, m_backupPath });

    EXPECT_EQ(r.errorMessage, r.ok ? QString() : QString("Cannot %1 the backup").arg(action));

    return r.ok;
}

bool ControlCommandBackupTest::spoilBackupFile(const char *fileName) const
{
    return FileUtil::writeFileData(
            m_backupPath + fileName, QByteArray("Not a database. ").repeated(256));
}

bool ControlCommandBackupTest::spoilBackupPage(const char *fileName) const
{
    constexpr int pageSize = 4096;

    const QString filePath = m_backupPath + fileName;

    int rootPage = 0;
    {
        SqliteDb db(filePath, SqliteDb::OpenDefaultReadOnly);
        if (!db.open())
            return false;

        rootPage = DbQuery(&db)
                           .sql("SELECT rootpage FROM main.sqlite_master WHERE name = 'app';")
                           .execute()
                           .toInt();
    }

    QFile file(filePath);

    return rootPage > 1 && file.open(QFile::ReadWrite) && file.seek((rootPage - 1) * pageSize)
            && file.write(QByteArray(pageSize, '\xA5')) == pageSize;
}

bool ControlCommandBackupTest::setTraffic(int bytes)
{
    return DbQuery(m_statManager.sqliteDb())
            .sql("INSERT OR REPLACE INTO traffic_day(traf_time, in_bytes, out_bytes)"
                 " VALUES(1, ?1, 0);")
            .vars({ bytes })
            .executeOk();
}

int ControlCommandBackupTest::traffic()
{
    return DbQuery(m_statManager.sqliteDb())
            .sql("SELECT in_bytes FROM traffic_day WHERE traf_time = 1;")
            .execute()
            .toInt();
}

bool ControlCommandBackupTest::addApp()
{
    App app;
    app.appOriginPath = app.appPath = "C:\\test\\app1.exe";

    return m_confAppManager.addOrUpdateApp(app);
}

TEST_F(ControlCommandBackupTest, exportImport)
{
    ASSERT_TRUE(setTraffic(1));
    ASSERT_TRUE(process("export"));

    ASSERT_TRUE(setTraffic(2));
    ASSERT_TRUE(addApp());

    // The windows are closed after the statistics' import
    int closedTraffic = 0;
    QObject::connect(&m_windowManager, &WindowManager::aboutToCloseAllWindows, &m_windowManager,
            [&] { closedTraffic = traffic(); });

    ASSERT_TRUE(process("import"));
    ASSERT_EQ(traffic(), 1);
    ASSERT_EQ(closedTraffic, 1);
    ASSERT_EQ(appCount(), 0);
    ASSERT_EQ(m_closeCount, 1);
}

// The ini's active Scenario is of the imported DB
TEST_F(ControlCommandBackupTest, importScenarios)
{
    const auto addScenario = [&](const QString &name) {
        Scenario scenario = m_confScenarioManager.newScenario();
        scenario.name = name;
        return m_confScenarioManager.addScenario(scenario) ? scenario.scenarioId : 0;
    };
    const auto activeName = [&] {
        Scenario scenario;
        m_confScenarioManager.loadScenarioById(scenario, m_confManager.conf().scenarioId());
        return scenario.name;
    };

    ASSERT_EQ(addScenario("Home"), 2);
    ASSERT_TRUE(m_confScenarioManager.switchScenario(2));
    ASSERT_TRUE(process("export"));

    ASSERT_TRUE(m_confScenarioManager.deleteScenario(2));
    ASSERT_EQ(addScenario("Work"), 2);
    ASSERT_TRUE(process("import"));

    ASSERT_EQ(m_confManager.conf().scenarioId(), 2);
    ASSERT_EQ(activeName(), "Home");
}

TEST_F(ControlCommandBackupTest, importNoConf)
{
    ASSERT_TRUE(setTraffic(1));
    ASSERT_TRUE(process("export"));
    ASSERT_TRUE(FileUtil::removeFile(m_backupPath + "test.config"));

    ASSERT_TRUE(setTraffic(2));

    // Neither the statistics are imported, nor the windows are closed
    ASSERT_FALSE(process("import"));
    ASSERT_EQ(traffic(), 2);
    ASSERT_EQ(m_closeCount, 0);
}

TEST_F(ControlCommandBackupTest, importBadConf)
{
    ASSERT_TRUE(setTraffic(1));
    ASSERT_TRUE(process("export"));

    ASSERT_TRUE(setTraffic(2));
    ASSERT_TRUE(addApp());

    // A damaged page with the readable version of the DB, then not a DB at all
    for (const bool isWhole : { false, true }) {
        ASSERT_TRUE(isWhole ? spoilBackupFile("test.config") : spoilBackupPage("test.config"));

        // Neither the statistics and options are imported, nor the windows are closed
        ASSERT_FALSE(process("import"));
        ASSERT_EQ(traffic(), 2);
        ASSERT_EQ(appCount(), 1);
        ASSERT_EQ(m_closeCount, 0);
    }
}

TEST_F(ControlCommandBackupTest, importNoStat)
{
    ASSERT_TRUE(process("export"));
    ASSERT_TRUE(FileUtil::removeFile(m_backupPath + "test.stat"));

    ASSERT_TRUE(setTraffic(2));
    ASSERT_TRUE(addApp());

    // The options of an old backup are imported
    ASSERT_TRUE(process("import"));
    ASSERT_EQ(traffic(), 2);
    ASSERT_EQ(appCount(), 0);
}

TEST_F(ControlCommandBackupTest, importBadStat)
{
    ASSERT_TRUE(process("export"));
    ASSERT_TRUE(spoilBackupFile("test.stat"));

    ASSERT_TRUE(setTraffic(2));
    ASSERT_TRUE(addApp());

    // Neither the options are imported, nor the windows are closed
    ASSERT_FALSE(process("import"));
    ASSERT_EQ(traffic(), 2);
    ASSERT_EQ(appCount(), 1);
    ASSERT_EQ(m_closeCount, 0);
}

TEST_F(ControlCommandBackupTest, exportStatFailed)
{
    // The file can't be replaced
    ASSERT_TRUE(FileUtil::makePath(m_backupPath + "test.stat"));

    ASSERT_FALSE(process("export"));

    // The options are exported anyway
    for (const char *fileName : { "test.config", "test.ini", "test.user.ini" }) {
        ASSERT_TRUE(FileUtil::fileExists(m_backupPath + fileName)) << fileName;
    }
}

TEST_F(ControlCommandBackupTest, exportNoStat)
{
    ASSERT_TRUE(setTraffic(1));
    ASSERT_TRUE(process("export"));

    ASSERT_TRUE(setTraffic(2));
    ASSERT_TRUE(addApp());

    // The statistics of the earlier export are removed
    ASSERT_TRUE(m_confManager.exportBackup(m_backupPath, /*withStat=*/false));
    ASSERT_FALSE(FileUtil::fileExists(m_backupPath + "test.stat"));

    ASSERT_TRUE(process("import"));
    ASSERT_EQ(traffic(), 2);
    ASSERT_EQ(appCount(), 1);
}

TEST_F(ControlCommandBackupTest, exportNoStatFailed)
{
    // The file can't be removed
    ASSERT_TRUE(FileUtil::makePath(m_backupPath + "test.stat"));

    ASSERT_FALSE(m_confManager.exportBackup(m_backupPath, /*withStat=*/false));

    // The options are exported anyway
    ASSERT_TRUE(FileUtil::fileExists(m_backupPath + "test.config"));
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
    ASSERT_EQ(list(ControlCommandScenario()).size(), 1);

    m_ioc.set<ConfManager>(m_confManager);
}
