#include "controlcommandprog.h"

#include <algorithm>

#include <appinfo/appinfoutil.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confrulemanager.h>
#include <conf/rule.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/variantutil.h>

#include "controlcommandutil.h"
#include "controlruletextutil.h"

using namespace Fort;

namespace {

enum ProgAction : qint8 {
    ProgActionInvalid = -1,
    ProgActionAllow = 0,
    ProgActionBlock,
    ProgActionKill,
    ProgActionAsk,
    ProgActionAdd,
    ProgActionList,
    ProgActionDel,
    ProgActionGet,
    ProgActionSet,
    ProgActionSetFilters,
    ProgActionGetFilters,
    ProgActionSetRules,
    ProgActionGetRules,
    ProgActionAddRule,
};

QStringList progActionNames()
{
    // Sync with enum ProgAction
    return { "allow", "block", "kill", "ask", "add", "list", "del", "get", "set", "set-filters",
        "get-filters", "set-rules", "get-rules", "add-rule" };
}

// Sync with enum ProgAction
inline constexpr App::Action appActions[] = { App::ActionAllow, App::ActionBlock,
    App::ActionKillProcess, App::ActionAsk };

App::Action appActionByProg(ProgAction progAction)
{
    return appActions[progAction];
}

// Allow, Block, Kill or Ask
bool isAppAction(ProgAction progAction)
{
    return progAction >= ProgActionAllow && progAction <= ProgActionAsk;
}

ProgAction progActionByApp(const App &app)
{
    const auto it = std::find(std::begin(appActions), std::end(appActions), app.action());

    return ProgAction(it - std::begin(appActions));
}

ProgAction progActionByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return ProgAction(progActionNames().indexOf(commandText));
}

int progActionArgsCount(ProgAction progAction)
{
    // The set actions have the fields, the <file-path> or the <rule-name> argument
    return (progAction >= ProgActionSet) ? 3 : 1;
}

bool isAppPathRequired(ProgAction progAction)
{
    return progAction != ProgActionAdd && progAction != ProgActionList;
}

// Of a file, not a mask, several paths, the System or a service
bool isAppFilePath(const QString &appPath)
{
    if (appPath.isEmpty() || appPath.contains('\n'))
        return false;

    return FileUtil::isAppFile(appPath) && !ConfUtil::hasWildcard(appPath);
}

// A program may be not installed yet. Checked by the client: an unavailable server's path
// takes many seconds
void checkClientAppFile(ProcessCommandResult &r, const QString &appPath)
{
    if (isAppFilePath(appPath) && AppInfoUtil::pathInfo(appPath).realPath.isEmpty()) {
        r.warnings.append("File not found: " + appPath);
    }
}

ProgAction clientProgAction(const QVariantList &args)
{
    bool report = false;
    const ProgAction progAction = progActionByText(args.value(0).toString(), report);

    // The running instance reports the invalid arguments
    return (args.size() >= progActionArgsCount(progAction)) ? progAction : ProgActionInvalid;
}

QString argAppPath(const QVariantList &args)
{
    return args.value(1).toString().trimmed();
}

bool loadAppByPath(ProcessCommandResult &r, App &app, const QString &appPath)
{
    app = confAppManager()->appByPath(appPath);

    if (!app.isValid()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound, "App not found",
                "Add the program first: prog allow \"" + appPath + '"');
    }

    return true;
}

bool reportCommandProgAction(ProcessCommandResult &r, const App &app)
{
    const auto progAction = progActionByApp(app);

    return ControlCommandUtil::setReportResult(r, progAction, progActionNames().value(progAction));
}

QVariantMap appFields(const App &app)
{
    return {
        { "action", progActionNames().value(progActionByApp(app)) },
        { "applyParent", app.applyParent },
        { "applyChild", app.applyChild },
        { "applySpecChild", app.applySpecChild },
        { "killChild", app.killChild },
        { "blockInbound", app.blockInbound },
        { "blockOutbound", app.blockOutbound },
        { "blockInet", app.blockInet },
        { "blockLan", app.blockLan },
        { "parked", app.parked },
        { "logStat", app.logStat },
        { "logAllowedConn", app.logAllowedConn },
        { "logBlockedConn", app.logBlockedConn },
        { "inLimitEnabled", app.inLimitEnabled },
        { "outLimitEnabled", app.outLimitEnabled },
        { "inLimit", QVariant::fromValue(app.speedLimits.in_limit_id) },
        { "outLimit", QVariant::fromValue(app.speedLimits.out_limit_id) },
        { "proxy", QVariant::fromValue(app.proxyId) },
        { "groups", ControlCommandUtil::maskIds(app.groups) },
        { "acceptZones", ControlCommandUtil::maskIds(app.zones.accept_mask) },
        { "rejectZones", ControlCommandUtil::maskIds(app.zones.reject_mask) },
    };
}

void fillAppFlags(App &app, const QVariantMap &fields)
{
    app.applyParent = fields["applyParent"].toBool();
    app.applyChild = fields["applyChild"].toBool();
    app.applySpecChild = fields["applySpecChild"].toBool();
    app.killChild = fields["killChild"].toBool();
    app.blockInbound = fields["blockInbound"].toBool();
    app.blockOutbound = fields["blockOutbound"].toBool();
    app.blockInet = fields["blockInet"].toBool();
    app.blockLan = fields["blockLan"].toBool();
    app.parked = fields["parked"].toBool();
    app.logStat = fields["logStat"].toBool();
    app.logAllowedConn = fields["logAllowedConn"].toBool();
    app.logBlockedConn = fields["logBlockedConn"].toBool();
    app.inLimitEnabled = fields["inLimitEnabled"].toBool();
    app.outLimitEnabled = fields["outLimitEnabled"].toBool();
}

void fillAppIds(App &app, const QVariantMap &fields)
{
    app.speedLimits.in_limit_id = fields["inLimit"].toUInt();
    app.speedLimits.out_limit_id = fields["outLimit"].toUInt();
    app.groups = ControlCommandUtil::idsMask(fields["groups"]);
    app.zones.accept_mask = ControlCommandUtil::idsMask(fields["acceptZones"]);
    app.zones.reject_mask = ControlCommandUtil::idsMask(fields["rejectZones"]);
}

bool fillAppAction(ProcessCommandResult &r, App &app, const QVariantMap &fields)
{
    // The App's actions only
    const QStringList actionNames = progActionNames().mid(0, int(std::size(appActions)));

    const int progAction = ControlCommandUtil::nameIndex(fields, "action", actionNames, r);
    if (progAction < 0)
        return false;

    app.setAction(appActionByProg(ProgAction(progAction)));

    return true;
}

bool isAppProxyIdValid(uint proxyId)
{
    switch (proxyId) {
    case App::ProxyIdUnset:
    case App::ProxyIdNone:
    case App::ProxyIdDefault:
        return true;
    default:
        return ControlCommandUtil::proxyExists(proxyId);
    }
}

bool fillAppProxy(ProcessCommandResult &r, App &app, const QVariantMap &fields)
{
    const uint proxyId = fields["proxy"].toUInt();

    // The field not given keeps its id, even of a missing Proxy
    if (proxyId == app.proxyId)
        return true;

    if (!isAppProxyIdValid(proxyId)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotFound, QString("Proxy not found: %1").arg(proxyId));
    }

    app.proxyId = proxyId;

    return true;
}

bool updateApp(ProcessCommandResult &r, App &app)
{
    return ControlCommandUtil::checkActionResult(
            r, confAppManager()->updateApp(app), "Cannot save the program");
}

bool setAppFields(ProcessCommandResult &r, App &app, const QVariantList &args)
{
    QVariantMap fields = appFields(app);

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    if (!fillAppAction(r, app, fields))
        return false;

    if (!fillAppProxy(r, app, fields))
        return false;

    fillAppFlags(app, fields);
    fillAppIds(app, fields);

    return updateApp(r, app);
}

// The JSON has also the texts of many lines and the lists
QVariantMap appObject(const App &app, bool isJson)
{
    QVariantMap fields = appFields(app);
    fields.insert("path", isJson ? FileUtil::normalizePath(app.appOriginPath) : app.appPath);
    fields.insert("id", app.appId);

    if (isJson) {
        QVariantList ruleIds;
        VariantUtil::vectorToList(app.ruleSet, ruleIds);

        fields.insert("filters", app.filtersText);
        fields.insert("rules", ruleIds);
    }

    return fields;
}

bool getAppFields(ProcessCommandResult &r, const App &app)
{
    return ControlCommandUtil::setObjectResult(r, appObject(app, r.isJson));
}

bool listApps(ProcessCommandResult &r)
{
    return ControlCommandUtil::listObjects(
            r, [](const auto &func) { return confAppManager()->walkApps(func); },
            [&](const App &app) { return appObject(app, r.isJson); });
}

// The text's start is kept for the place of its error
QString withoutEndSpaces(QString text)
{
    while (!text.isEmpty() && text.back().isSpace()) {
        text.chop(1);
    }

    return text;
}

bool setAppFilters(ProcessCommandResult &r, App &app, const QString &filtersText)
{
    Rule rule;
    ConfUtil::parseAppFiltersText(withoutEndSpaces(filtersText), rule);

    if (!ControlRuleTextUtil::validateRuleText(r, rule.ruleText))
        return false;

    rule.ruleText = rule.ruleText.trimmed();

    app.filtersText = ConfUtil::appFiltersText(rule);

    return updateApp(r, app);
}

bool getAppFilters(ProcessCommandResult &r, const App &app)
{
    // The client writes the text to the file
    r.errorMessage = app.filtersText;

    return true;
}

bool addAppRuleByName(ProcessCommandResult &r, RuleSetList &ruleSet, const QString &ruleName)
{
    if (ruleSet.size() >= ConfUtil::ruleSetMaxCount()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorTooLarge, "Too many Rules");
    }

    Rule rule;
    if (!ControlCommandUtil::findRuleByName(ruleName, rule, r))
        return false;

    if ((Rule::ruleTypeBit(rule.ruleType) & Rule::assignedRuleTypes()) == 0) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Not an App or Preset Rule: " + ruleName);
    }

    if (ruleSet.contains(rule.ruleId)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorAlreadyExists, "Duplicate Rule: " + ruleName);
    }

    ruleSet.append(rule.ruleId);

    return true;
}

// The Rules' names, one per line
bool setAppRules(ProcessCommandResult &r, App &app, const QString &rulesText)
{
    RuleSetList ruleSet;

    for (const QString &line : rulesText.split('\n', Qt::SkipEmptyParts)) {
        const QString ruleName = line.trimmed();
        if (ruleName.isEmpty())
            continue;

        if (!addAppRuleByName(r, ruleSet, ruleName))
            return false;
    }

    app.ruleSet = ruleSet;

    return updateApp(r, app);
}

bool addAppRule(ProcessCommandResult &r, const App &app, const QString &ruleName)
{
    RuleSetList ruleSet = app.ruleSet;

    if (!addAppRuleByName(r, ruleSet, ruleName))
        return false;

    return ControlCommandUtil::checkActionResult(
            r, confAppManager()->addAppsRule({ app.appId }, ruleSet.last()), "Cannot add the rule");
}

bool getAppRules(ProcessCommandResult &r, const App &app)
{
    // The client writes the text to the file
    r.errorMessage = confRuleManager()->ruleNamesByIds(app.ruleSet).join('\n');

    return true;
}

using AppActionFunc = bool (*)(ProcessCommandResult &r, App &app, const QVariantList &args);

// Sync with enum ProgAction, from ProgActionDel
inline constexpr AppActionFunc appActionFuncs[] = {
    // Delete
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return ControlCommandUtil::checkActionResult(
                r, confAppManager()->deleteApps({ app.appId }), "Cannot delete the program");
    },
    // Get
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppFields(r, app);
    },
    // Set
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppFields(r, app, args);
    },
    // Set Filters
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppFilters(r, app, args.value(2).toString());
    },
    // Get Filters
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppFilters(r, app);
    },
    // Set Rules
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppRules(r, app, args.value(2).toString());
    },
    // Get Rules
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppRules(r, app);
    },
    // Add Rule
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return addAppRule(r, app, args.value(2).toString());
    },
};

static_assert(std::size(appActionFuncs) == ProgActionAddRule - ProgActionDel + 1);

bool processCommandAppAction(
        ProcessCommandResult &r, const QVariantList &args, ProgAction progAction, bool report)
{
    App app;

    if (!loadAppByPath(r, app, argAppPath(args)))
        return false;

    if (report) {
        return reportCommandProgAction(r, app);
    }

    return appActionFuncs[progAction - ProgActionDel](r, app, args);
}

bool processCommandProgAction(
        ProcessCommandResult &r, const QVariantList &args, ProgAction progAction, bool report)
{
    // Report, Delete or the App's fields
    if (report || progAction >= ProgActionDel) {
        return processCommandAppAction(r, args, progAction, report);
    }

    const QString appPath = argAppPath(args);

    switch (progAction) {
    case ProgActionAdd: {
        return ControlCommandUtil::checkActionResult(r,
                windowManager()->showProgramEditForm(appPath), "Cannot show the program's window");
    }
    case ProgActionList: {
        return listApps(r);
    }
    default: // Allow, Block, Kill or Ask
        return ControlCommandUtil::checkActionResult(r,
                confAppManager()->addOrUpdateAppPath(appPath, appActionByProg(progAction)),
                "Cannot save the program");
    }
}

}

ControlCommandHelp ControlCommandProg::help() const
{
    return {
        .summary = "Manage the programs: their action, settings, filters and rules",
        .usages = { "prog list", "prog allow|block|kill|ask|add|del|report|get <app-path>",
                "prog set <app-path> <key>=<value>...", "prog add-rule <app-path> <rule-name>",
                "prog set-filters|get-filters|set-rules|get-rules <app-path> <file-path>" },
        .notes = { "<key>: as printed by prog get, except id and path; the groups, zones, speed "
                   "limits and proxy by their ids or unique names",
                "<file-path> of set-filters and set-rules: - is the standard input",
                "The file of set-rules has a Rule's name per line" },
    };
}

bool ControlCommandProg::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const ProgAction progAction = progActionByText(args.value(0).toString(), report);

    const bool isValidAction = (progAction != ProgActionInvalid || report);
    if (!isValidAction || args.size() < progActionArgsCount(progAction)) {
        return setUsageResult(r);
    }

    if (isAppPathRequired(progAction) && argAppPath(args).isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "<app-path> is empty");
    }

    return true;
}

bool ControlCommandProg::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const ProgAction progAction = progActionByText(p.args.value(0).toString(), report);

    return processCommandProgAction(r, p.args, progAction, report);
}

bool ControlCommandProg::needsWindows(const QVariantList &args) const
{
    // The add action shows the program's edit form
    bool report = false;
    return progActionByText(args.value(0).toString(), report) == ProgActionAdd;
}

bool ControlCommandProg::isReadOnly(const QVariantList &args) const
{
    bool report = false;

    switch (progActionByText(args.value(0).toString(), report)) {
    case ProgActionList:
    case ProgActionGet:
    case ProgActionGetFilters:
    case ProgActionGetRules:
        return true;
    default:
        return report;
    }
}

bool ControlCommandProg::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    // The other actions find the already saved Program by its path as is
    if (isAppAction(clientProgAction(args))) {
        ControlCommandUtil::convertClientAppPathArg(args, 1);
        checkClientAppFile(r, argAppPath(args));
    }

    return ControlCommandBase::prepareClientArgs(args, r);
}

ControlCommandBase::ClientFileArg ControlCommandProg::clientFileArg(const QVariantList &args) const
{
    switch (clientProgAction(args)) {
    case ProgActionSetFilters:
    case ProgActionSetRules:
        return ClientFileRead;
    case ProgActionGetFilters:
    case ProgActionGetRules:
        return ClientFileWrite;
    default:
        return ClientFileNone;
    }
}
