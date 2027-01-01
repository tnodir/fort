#pragma once

#include <conf/speedlimit.h>
#include <control/command/controlcommandutil.h>
#include <util/conf/confutil.h>

#include "tst_controlcommandlist.h"

class ControlCommandObjectTest : public ControlCommandListTest
{
protected:
    // An object of each type, named A, and a program
    void addObjects();

    static void checkNotFound(const ControlCommandBase &command, const QVariantList &args,
            const QString &errorMessage);
};

void ControlCommandObjectTest::addObjects()
{
    m_zoneListModel.setUp();

    ASSERT_TRUE(process(ControlCommandGroup(), { "add", "A" }).ok);
    ASSERT_TRUE(process(ControlCommandZone(), { "add", "A", "1.1.1.1" }).ok);
    ASSERT_TRUE(process(ControlCommandProxy(), { "add", "A", "127.0.0.1", "1080" }).ok);
    ASSERT_TRUE(process(ControlCommandPeriod(), { "add", "A", "1-5/09:00-18:00" }).ok);
    ASSERT_TRUE(process(ControlCommandRule(), { "add", "A", "tcp(80)" }).ok);
    ASSERT_TRUE(process(ControlCommandScenario(), { "add", "A" }).ok);
    ASSERT_TRUE(process(ControlCommandProg(), { "allow", "C:\\a.exe" }).ok);
}

void ControlCommandObjectTest::checkNotFound(
        const ControlCommandBase &command, const QVariantList &args, const QString &errorMessage)
{
    const ProcessCommandResult r = process(command, args);

    ASSERT_FALSE(r.ok) << errorMessage.toStdString();
    ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << errorMessage.toStdString();
    ASSERT_EQ(r.errorMessage, errorMessage);
    ASSERT_FALSE(r.hint.isEmpty()) << errorMessage.toStdString();

    // The exit code is 99
    ProcessCommandResult textResult = r;
    ASSERT_TRUE(ControlCommandUtil::setTextErrorResult(textResult, r.ok));
    ASSERT_EQ(int(textResult.commandResult), 99);

    ProcessCommandResult jsonResult = r;
    ASSERT_TRUE(ControlCommandUtil::setJsonErrorResult(jsonResult));
    ASSERT_EQ(int(jsonResult.commandResult), 99);
}

// The objects are given by their ids or unique names
TEST_F(ControlCommandObjectTest, objectNames)
{
    m_zoneListModel.setUp();

    struct
    {
        const ControlCommandBase &command;
        const char *title;
        QVariantList addArgs; // after the name
    } const objects[] = {
        { ControlCommandGroup(), "Group", {} },
        { ControlCommandZone(), "Zone", { "1.1.1.1" } },
        { ControlCommandProxy(), "Proxy", { "127.0.0.1", "1080" } },
        { ControlCommandPeriod(), "Time Period", { "1-5/09:00-18:00" } },
        { ControlCommandScenario(), "Scenario", {} },
    };

    for (const auto &object : objects) {
        const auto add = [&](const QString &name) {
            const ProcessCommandResult r =
                    process(object.command, QVariantList { "add", name } + object.addArgs);
            EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();
            return r.errorMessage;
        };
        const auto del = [&](const QString &text) {
            return process(object.command, { "del", text });
        };
        const QString title = object.title;

        const QString firstId = add("My, name");
        const QString secondId = add("Twin");
        const QString thirdId = add("Twin");

        ProcessCommandResult r = del("Twin");
        ASSERT_FALSE(r.ok) << object.title;
        ASSERT_EQ(r.errorCode, Control::ErrorAmbiguous);
        ASSERT_EQ(r.errorMessage, title + " name is ambiguous: Twin");
        ASSERT_EQ(r.hint, "Use the id: " + secondId + ", " + thirdId);

        // The exact name only
        for (const char *name : { "twin", "Twi", "", "0", "-1", "257", "99999999999" }) {
            r = del(name);
            ASSERT_FALSE(r.ok) << object.title << name;
            ASSERT_EQ(r.errorCode, Control::ErrorNotFound);
            ASSERT_EQ(r.errorMessage, title + " not found: " + name);
            ASSERT_TRUE(r.hint.startsWith("Existing: ")) << r.hint.toStdString();
            ASSERT_TRUE(r.hint.contains(firstId + " My, name")) << r.hint.toStdString();
        }

        ASSERT_TRUE(del(thirdId).ok);
        ASSERT_TRUE(del("Twin").ok);
        ASSERT_TRUE(del("My, name").ok);
        ASSERT_EQ(del("My, name").errorCode, Control::ErrorNotFound);
    }

    ASSERT_EQ(process(ControlCommandGroup(), { "del", "1" }).hint, "None exists");

    // A number is always the id
    ASSERT_EQ(process(ControlCommandGroup(), { "add", "2" }).errorMessage, "1");
    ASSERT_EQ(process(ControlCommandGroup(), { "del", "2" }).errorCode, Control::ErrorNotFound);
    ASSERT_TRUE(process(ControlCommandGroup(), { "del", "1" }).ok);

    // The default Scenario has no own name
    ASSERT_TRUE(process(ControlCommandScenario(), { "switch", "Default" }).ok);
}

TEST_F(ControlCommandObjectTest, fieldNames)
{
    const ControlCommandProg command;

    m_zoneListModel.setUp();

    for (const char *name : { "A", "B b", "C" }) {
        ASSERT_TRUE(process(ControlCommandGroup(), { "add", name }).ok);
        ASSERT_TRUE(process(ControlCommandZone(), { "add", name, "1.1.1.1" }).ok);
        ASSERT_TRUE(process(ControlCommandProxy(), { "add", name, "127.0.0.1", "1080" }).ok);
        ASSERT_TRUE(process(ControlCommandPeriod(), { "add", name, "1-5/09:00-18:00" }).ok);
    }

    ASSERT_TRUE(process(command, { "allow", "C:\\a.exe" }).ok);
    ASSERT_TRUE(process(command,
            { "set", "C:\\a.exe", "groups=C, A", "acceptZones=B b,3", "rejectZones=A",
                    "proxy=B b" })
                    .ok);

    const QJsonObject appObject = json(command, { "get", "C:\\a.exe" }).object();
    ASSERT_EQ(appObject["groups"].toArray(), QJsonArray({ 1, 3 }));
    ASSERT_EQ(appObject["acceptZones"].toArray(), QJsonArray({ 2, 3 }));
    ASSERT_EQ(appObject["rejectZones"].toArray(), QJsonArray { 1 });
    ASSERT_EQ(appObject["proxy"].toInt(), 2);

    // Nothing is set with an unknown name
    const ProcessCommandResult r =
            process(command, { "set", "C:\\a.exe", "proxy=A", "groups=A,D" });
    ASSERT_EQ(r.errorCode, Control::ErrorNotFound);
    ASSERT_EQ(r.errorMessage, "Group not found: D");
    ASSERT_EQ(json(command, { "get", "C:\\a.exe" }).object(), appObject);

    // The empty list and the numbers of no object
    ASSERT_TRUE(process(command, { "set", "C:\\a.exe", "groups=", "proxy=0" }).ok);
    ASSERT_TRUE(json(command, { "get", "C:\\a.exe" }).object()["groups"].toArray().isEmpty());

    ASSERT_TRUE(process(ControlCommandGroup(), { "set", "B b", "period=C" }).ok);
    ASSERT_EQ(json(ControlCommandGroup(), { "list" }).array()[1].toObject()["period"].toInt(), 3);

    ASSERT_TRUE(process(ControlCommandAddr(), { "set-zones", "local-net", "A,B b" }).ok);
    ASSERT_EQ(process(ControlCommandAddr(), { "get-zones", "local-net" }).errorMessage, "1,2");
    ASSERT_EQ(process(ControlCommandAddr(), { "set-zones", "local-net", "D" }).errorMessage,
            "Zone not found: D");

    ASSERT_TRUE(process(ControlCommandProxy(), { "default", "C" }).ok);
    ASSERT_EQ(Fort::conf().defaultProxy().proxyId, 3);
}

// A number has to be of an existing object, nothing is saved with another one
TEST_F(ControlCommandObjectTest, fieldNumbers)
{
    addObjects();

    const struct
    {
        const ControlCommandBase &command;
        QVariantList args;
        QVariantList listArgs;
        QStringList fields; // and the title
    } tests[] = {
        { ControlCommandProg(), { "set", "C:\\a.exe", "parked=1" }, { "list" },
                { "groups Group", "acceptZones Zone", "rejectZones Zone", "proxy Proxy" } },
        { ControlCommandRule(), { "set", "A", "notes=N" }, { "list" },
                { "acceptZones Zone", "rejectZones Zone", "period Time Period" } },
        { ControlCommandGroup(), { "set", "1", "notes=N" }, { "list" }, { "period Time Period" } },
        { ControlCommandProxy(), { "add", "B", "127.0.0.1", "1080" }, { "list" },
                { "acceptZones Zone", "rejectZones Zone" } },
        { ControlCommandScenario(), { "set", "2", "notes=N" }, { "list" },
                { "groups Group", "proxy Proxy" } },
    };

    for (const auto &test : tests) {
        const QString oldList = process(test.command, test.listArgs).errorMessage;

        for (const QString &field : test.fields) {
            const QString key = field.section(' ', 0, 0);
            const QString title = field.section(' ', 1);

            for (const char *number : { "2", "33", "100", "257", "-1" }) {
                checkNotFound(test.command, test.args + QVariantList { key + '=' + number },
                        title + " not found: " + number);
            }
        }

        ASSERT_EQ(process(test.command, test.listArgs).errorMessage, oldList);
    }
}

TEST_F(ControlCommandObjectTest, noObjectNumbers)
{
    addObjects();

    // A list has none
    checkNotFound(ControlCommandProg(), { "set", "C:\\a.exe", "groups=1,0" }, "Group not found: 0");

    for (const char *zones : { "2", "1,2", "0" }) {
        checkNotFound(ControlCommandAddr(), { "set-zones", "local-net", zones },
                QString("Zone not found: ") + QString(zones).section(',', -1));
    }
    ASSERT_TRUE(process(ControlCommandAddr(), { "get-zones", "local-net" }).errorMessage.isEmpty());

    // 0 is of no object
    ASSERT_TRUE(process(ControlCommandRule(), { "set", "A", "period=1" }).ok);
    ASSERT_TRUE(process(ControlCommandRule(), { "set", "A", "period=0" }).ok);
    ASSERT_TRUE(process(ControlCommandGroup(), { "set", "1", "period=0" }).ok);
    ASSERT_TRUE(process(ControlCommandScenario(), { "set", "2", "proxy=1" }).ok);
    ASSERT_TRUE(process(ControlCommandScenario(), { "set", "2", "proxy=0" }).ok);

    // The special Proxies are of a program only
    for (const int proxyId : { 1, int(App::ProxyIdNone), int(App::ProxyIdDefault), 0 }) {
        const QString field = QString("proxy=%1").arg(proxyId);

        ASSERT_TRUE(process(ControlCommandProg(), { "set", "C:\\a.exe", field }).ok) << proxyId;
        ASSERT_EQ(m_confAppManager.appByPath("C:\\a.exe").proxyId, proxyId);
    }

    for (const char *proxyId : { "254", "255" }) {
        checkNotFound(ControlCommandScenario(), { "set", "2", QString("proxy=") + proxyId },
                QString("Proxy not found: ") + proxyId);
    }

    // An empty value is invalid
    ASSERT_EQ(process(ControlCommandRule(), { "set", "A", "period=" }).errorCode,
            Control::ErrorInvalidArgument);
}

TEST_F(ControlCommandObjectTest, progSpeedLimits)
{
    const ControlCommandProg command;

    const auto setFields = [&](const QVariantList &fields) {
        return process(command, QVariantList { "set", "C:\\a.exe" } + fields);
    };
    const auto speedLimits = [&] { return m_confAppManager.appByPath("C:\\a.exe").speedLimits; };

    for (const char *name : { "Slow", "Fast" }) {
        SpeedLimit limit;
        limit.name = name;
        ASSERT_TRUE(m_confSpeedLimitManager.addOrUpdateSpeedLimit(limit));
    }

    ASSERT_TRUE(process(command, { "allow", "C:\\a.exe" }).ok);
    ASSERT_TRUE(setFields({ "inLimit=1", "outLimit=Fast" }).ok);
    ASSERT_EQ(speedLimits().in_limit_id, 1);
    ASSERT_EQ(speedLimits().out_limit_id, 2);

    for (const char *key : { "inLimit=", "outLimit=" }) {
        for (const char *limit : { "3", "33", "254", "257", "Bad" }) {
            const ProcessCommandResult r = setFields({ "inLimit=2", QString(key) + limit });
            ASSERT_FALSE(r.ok) << key << limit;
            ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << key << limit;
            ASSERT_EQ(r.errorMessage, QString("Speed Limit not found: ") + limit);
            ASSERT_EQ(r.hint, "Existing: 1 Slow, 2 Fast");
        }
    }
    ASSERT_EQ(speedLimits().in_limit_id, 1);
    ASSERT_EQ(speedLimits().out_limit_id, 2);

    // No limit
    ASSERT_TRUE(setFields({ "inLimit=0" }).ok);
    ASSERT_EQ(speedLimits().in_limit_id, 0);
    ASSERT_EQ(speedLimits().out_limit_id, 2);
}

// Only the given fields are checked
TEST_F(ControlCommandObjectTest, missingObjectsStay)
{
    ASSERT_TRUE(process(ControlCommandProg(), { "allow", "C:\\a.exe" }).ok);

    App app = m_confAppManager.appByPath("C:\\a.exe");
    app.proxyId = 5;
    app.groups = 0x10;
    app.zones.accept_mask = 0x10;
    ASSERT_TRUE(m_confAppManager.updateApp(app));

    ASSERT_TRUE(process(ControlCommandProg(), { "set", "C:\\a.exe", "parked=1" }).ok);

    app = m_confAppManager.appByPath("C:\\a.exe");
    ASSERT_TRUE(app.parked);
    ASSERT_EQ(app.proxyId, 5);
    ASSERT_EQ(app.groups, 0x10);
    ASSERT_EQ(app.zones.accept_mask, 0x10);

    ASSERT_EQ(process(ControlCommandProg(), { "set", "C:\\a.exe", "proxy=5" }).errorCode,
            Control::ErrorNotFound);

    Scenario scenario = m_confScenarioManager.newScenario();
    scenario.name = "A";
    scenario.defaultProxy.proxyId = 5;
    scenario.groupsOnMask = 0x10;
    ASSERT_TRUE(m_confScenarioManager.addScenario(scenario));

    ASSERT_TRUE(process(ControlCommandScenario(), { "set", "2", "notes=N" }).ok);
    ASSERT_TRUE(m_confScenarioManager.loadScenarioById(scenario, 2));
    ASSERT_EQ(scenario.notes, "N");
    ASSERT_EQ(scenario.defaultProxy.proxyId, 5);
    ASSERT_EQ(scenario.groupsOnMask, 0x10);
}

TEST_F(ControlCommandObjectTest, progAddRule)
{
    const ControlCommandProg command;

    const auto addRule = [&](const QString &ruleName) {
        return process(command, { "add-rule", "C:\\a.exe", ruleName });
    };
    const auto ruleIds = [&] {
        return json(command, { "get", "C:\\a.exe" }).object()["rules"].toArray();
    };

    for (const char *name : { "A", "B" }) {
        ASSERT_TRUE(process(ControlCommandRule(), { "add", name, "tcp(80)" }).ok);
    }
    ASSERT_TRUE(
            process(ControlCommandRule(), { "add", "Global", "tcp(80)", "type=global-before" }).ok);

    ASSERT_EQ(addRule("A").errorMessage, "App not found");

    // Added to the end, the program's other settings stay
    ASSERT_TRUE(process(command, { "block", "C:\\a.exe" }).ok);
    ASSERT_TRUE(addRule("B").ok);
    ASSERT_TRUE(addRule("A").ok);
    ASSERT_EQ(ruleIds(), QJsonArray({ 2, 1 }));
    ASSERT_TRUE(m_confAppManager.appByPath("C:\\a.exe").blocked);

    ASSERT_EQ(addRule("A").errorCode, Control::ErrorAlreadyExists);
    ASSERT_EQ(addRule("Global").errorCode, Control::ErrorInvalidArgument);
    ASSERT_EQ(addRule("C").errorCode, Control::ErrorNotFound);
    ASSERT_FALSE(process(command, { "add-rule", "C:\\a.exe" }).ok);
    ASSERT_EQ(ruleIds(), QJsonArray({ 2, 1 }));

    for (int i = ruleIds().size(); i < ConfUtil::ruleSetMaxCount(); ++i) {
        const QString name = QString("Rule %1").arg(i);
        ASSERT_TRUE(process(ControlCommandRule(), { "add", name, "tcp(80)" }).ok);
        ASSERT_TRUE(addRule(name).ok) << i;
    }

    ASSERT_TRUE(process(ControlCommandRule(), { "add", "Last", "tcp(80)" }).ok);
    ASSERT_EQ(addRule("Last").errorCode, Control::ErrorTooLarge);
}

TEST_F(ControlCommandObjectTest, reasonFields)
{
    m_zoneListModel.setUp();

    ASSERT_TRUE(process(ControlCommandRule(), { "add", "My Rule", "tcp(80)" }).ok);
    ASSERT_TRUE(process(ControlCommandZone(), { "add", "My Zone", "1.1.1.1" }).ok);

    ASSERT_EQ(ControlCommandUtil::reasonFields(FORT_CONN_REASON_RULE, 1, 1),
            QVariantMap({ { "reason", int(FORT_CONN_REASON_RULE) }, { "reasonText", "Rule" },
                    { "rule", 1 }, { "ruleName", "My Rule" }, { "zone", 1 },
                    { "zoneName", "My Zone" } }));

    const QVariantMap fields = ControlCommandUtil::reasonFields(FORT_CONN_REASON_FILTER_MODE, 0, 0);
    ASSERT_EQ(fields["reasonText"].toString(), "Filter Mode");
    ASSERT_TRUE(fields["ruleName"].toString().isEmpty());
    ASSERT_TRUE(fields["zoneName"].toString().isEmpty());
}
