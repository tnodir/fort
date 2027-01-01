#include "control.h"

#include <QHash>

#include <iterator>

namespace Control {

#define CASE_STRING(id) { id, #id }

static const QHash<Command, const char *> g_commandNames = {
    CASE_STRING(CommandNone),

    CASE_STRING(CommandMain),
    CASE_STRING(CommandGraph),
    CASE_STRING(CommandFilter),
    CASE_STRING(CommandFilterMode),
    CASE_STRING(CommandBlock),
    CASE_STRING(CommandProg),
    CASE_STRING(CommandGroup),
    CASE_STRING(CommandConf),
    CASE_STRING(CommandBackup),
    CASE_STRING(CommandZone),
    CASE_STRING(CommandRule),
    CASE_STRING(CommandAddr),
    CASE_STRING(CommandDns),
    CASE_STRING(CommandPeriod),
    CASE_STRING(CommandProxy),
    CASE_STRING(CommandScenario),
    CASE_STRING(CommandSimulate),
    CASE_STRING(CommandConn),
    CASE_STRING(CommandTraffic),
    CASE_STRING(CommandHistory),
    CASE_STRING(CommandPending),
    CASE_STRING(CommandWindow),
    CASE_STRING(CommandUi),
    CASE_STRING(CommandReport),

    CASE_STRING(Rpc_Result_Ok),
    CASE_STRING(Rpc_Result_Error),
    CASE_STRING(Rpc_Result_PasswordWait),

    CASE_STRING(Rpc_RpcManager_initClient),

    CASE_STRING(Rpc_ActivityManager_changed),

    CASE_STRING(Rpc_AppInfoManager_lookupAppInfo),
    CASE_STRING(Rpc_AppInfoManager_checkLookupInfoFinished),
    CASE_STRING(Rpc_AppInfoManager_lookupContentHash),
    CASE_STRING(Rpc_AppInfoManager_lookupContentHashFinished),

    CASE_STRING(Rpc_AutoUpdateManager_startDownload),
    CASE_STRING(Rpc_AutoUpdateManager_runInstaller),
    CASE_STRING(Rpc_AutoUpdateManager_updateState),
    CASE_STRING(Rpc_AutoUpdateManager_restartClients),

    CASE_STRING(Rpc_ConfManager_saveVariant),
    CASE_STRING(Rpc_ConfManager_exportMasterBackup),
    CASE_STRING(Rpc_ConfManager_importMasterBackup),
    CASE_STRING(Rpc_ConfManager_checkPassword),
    CASE_STRING(Rpc_ConfManager_simulateConn),
    CASE_STRING(Rpc_ConfManager_confChanged),
    CASE_STRING(Rpc_ConfManager_imported),

    CASE_STRING(Rpc_ConfAppManager_addOrUpdateAppPath),
    CASE_STRING(Rpc_ConfAppManager_addOrUpdateApp),
    CASE_STRING(Rpc_ConfAppManager_updateAppName),
    CASE_STRING(Rpc_ConfAppManager_acceptAppFileChanges),
    CASE_STRING(Rpc_ConfAppManager_deleteApps),
    CASE_STRING(Rpc_ConfAppManager_clearAlerts),
    CASE_STRING(Rpc_ConfAppManager_purgeApps),
    CASE_STRING(Rpc_ConfAppManager_updateAppsBlocked),
    CASE_STRING(Rpc_ConfAppManager_updateAppsTimer),
    CASE_STRING(Rpc_ConfAppManager_updateAppsGroup),
    CASE_STRING(Rpc_ConfAppManager_addAppsRule),
    CASE_STRING(Rpc_ConfAppManager_updateAppsProxy),
    CASE_STRING(Rpc_ConfAppManager_updateAppsBind),
    CASE_STRING(Rpc_ConfAppManager_importAppsBackup),
    CASE_STRING(Rpc_ConfAppManager_updateDriverConf),
    CASE_STRING(Rpc_ConfAppManager_appAlerted),
    CASE_STRING(Rpc_ConfAppManager_appsChanged),
    CASE_STRING(Rpc_ConfAppManager_appUpdated),
    CASE_STRING(Rpc_ConfAppManager_appDeleted),

    CASE_STRING(Rpc_ConfPublisherManager_addPublisher),
    CASE_STRING(Rpc_ConfPublisherManager_updatePublisherRoots),
    CASE_STRING(Rpc_ConfPublisherManager_deletePublisher),
    CASE_STRING(Rpc_ConfPublisherManager_addTrustedPublisher),
    CASE_STRING(Rpc_ConfPublisherManager_updateTrustedPublisherEnabled),
    CASE_STRING(Rpc_ConfPublisherManager_deleteTrustedPublisher),
    CASE_STRING(Rpc_ConfPublisherManager_publishersChanged),

    CASE_STRING(Rpc_ConfRuleManager_addOrUpdateRule),
    CASE_STRING(Rpc_ConfRuleManager_deleteRule),
    CASE_STRING(Rpc_ConfRuleManager_updateRuleName),
    CASE_STRING(Rpc_ConfRuleManager_updateRuleEnabled),
    CASE_STRING(Rpc_ConfRuleManager_updateRuleText),
    CASE_STRING(Rpc_ConfRuleManager_addDefaultPresetRules),
    CASE_STRING(Rpc_ConfRuleManager_ruleAdded),
    CASE_STRING(Rpc_ConfRuleManager_ruleRemoved),
    CASE_STRING(Rpc_ConfRuleManager_ruleUpdated),
    CASE_STRING(Rpc_ConfRuleManager_trayMenuUpdated),

    CASE_STRING(Rpc_ConfZoneManager_addOrUpdateZone),
    CASE_STRING(Rpc_ConfZoneManager_deleteZone),
    CASE_STRING(Rpc_ConfZoneManager_updateZoneName),
    CASE_STRING(Rpc_ConfZoneManager_updateZoneEnabled),
    CASE_STRING(Rpc_ConfZoneManager_zoneAdded),
    CASE_STRING(Rpc_ConfZoneManager_zoneRemoved),
    CASE_STRING(Rpc_ConfZoneManager_zoneUpdated),

    CASE_STRING(Rpc_ConfGroupManager_addOrUpdateGroup),
    CASE_STRING(Rpc_ConfGroupManager_deleteGroup),
    CASE_STRING(Rpc_ConfGroupManager_updateGroupName),
    CASE_STRING(Rpc_ConfGroupManager_updateGroupEnabled),
    CASE_STRING(Rpc_ConfGroupManager_groupAdded),
    CASE_STRING(Rpc_ConfGroupManager_groupRemoved),
    CASE_STRING(Rpc_ConfGroupManager_groupUpdated),

    CASE_STRING(Rpc_ConfSpeedLimitManager_addOrUpdateSpeedLimit),
    CASE_STRING(Rpc_ConfSpeedLimitManager_deleteSpeedLimit),
    CASE_STRING(Rpc_ConfSpeedLimitManager_updateSpeedLimitName),
    CASE_STRING(Rpc_ConfSpeedLimitManager_updateSpeedLimitEnabled),
    CASE_STRING(Rpc_ConfSpeedLimitManager_speedLimitAdded),
    CASE_STRING(Rpc_ConfSpeedLimitManager_speedLimitRemoved),
    CASE_STRING(Rpc_ConfSpeedLimitManager_speedLimitUpdated),

    CASE_STRING(Rpc_ConfProxyManager_addOrUpdateProxy),
    CASE_STRING(Rpc_ConfProxyManager_deleteProxy),
    CASE_STRING(Rpc_ConfProxyManager_updateProxyName),
    CASE_STRING(Rpc_ConfProxyManager_proxyAdded),
    CASE_STRING(Rpc_ConfProxyManager_proxyRemoved),
    CASE_STRING(Rpc_ConfProxyManager_proxyUpdated),
    CASE_STRING(Rpc_ConfProxyManager_proxyRenamed),

    CASE_STRING(Rpc_ConfBindManager_addOrUpdateBind),
    CASE_STRING(Rpc_ConfBindManager_deleteBind),
    CASE_STRING(Rpc_ConfBindManager_bindAdded),
    CASE_STRING(Rpc_ConfBindManager_bindRemoved),
    CASE_STRING(Rpc_ConfBindManager_bindUpdated),

    CASE_STRING(Rpc_ConfScenarioManager_addScenario),
    CASE_STRING(Rpc_ConfScenarioManager_updateScenario),
    CASE_STRING(Rpc_ConfScenarioManager_deleteScenario),
    CASE_STRING(Rpc_ConfScenarioManager_switchScenario),
    CASE_STRING(Rpc_ConfScenarioManager_scenarioAdded),
    CASE_STRING(Rpc_ConfScenarioManager_scenarioRemoved),
    CASE_STRING(Rpc_ConfScenarioManager_scenarioUpdated),

    CASE_STRING(Rpc_ConfTimePeriodManager_addOrUpdateTimePeriod),
    CASE_STRING(Rpc_ConfTimePeriodManager_deleteTimePeriod),
    CASE_STRING(Rpc_ConfTimePeriodManager_updateTimePeriodName),
    CASE_STRING(Rpc_ConfTimePeriodManager_updateTimePeriodEnabled),
    CASE_STRING(Rpc_ConfTimePeriodManager_timePeriodAdded),
    CASE_STRING(Rpc_ConfTimePeriodManager_timePeriodRemoved),
    CASE_STRING(Rpc_ConfTimePeriodManager_timePeriodUpdated),

    CASE_STRING(Rpc_DnsManager_updateState),
    CASE_STRING(Rpc_DnsManager_testServers),
    CASE_STRING(Rpc_DnsManager_serverTested),

    CASE_STRING(Rpc_DriverManager_updateState),
    CASE_STRING(Rpc_DriverManager_readSpeedLimitStatus),

    CASE_STRING(Rpc_QuotaManager_alert),

    CASE_STRING(Rpc_StatManager_flushMasterTraffic),
    CASE_STRING(Rpc_StatManager_deleteStatApp),
    CASE_STRING(Rpc_StatManager_resetAppTrafTotals),
    CASE_STRING(Rpc_StatManager_exportMasterBackup),
    CASE_STRING(Rpc_StatManager_importMasterBackup),
    CASE_STRING(Rpc_StatManager_clearTraffic),
    CASE_STRING(Rpc_StatManager_trafficCleared),
    CASE_STRING(Rpc_StatManager_appStatRemoved),
    CASE_STRING(Rpc_StatManager_appCreated),
    CASE_STRING(Rpc_StatManager_appUpdated),
    CASE_STRING(Rpc_StatManager_trafficAdded),
    CASE_STRING(Rpc_StatManager_appTrafTotalsResetted),

    CASE_STRING(Rpc_StatConnManager_deleteConn),
    CASE_STRING(Rpc_StatConnManager_deleteConns),
    CASE_STRING(Rpc_StatConnManager_deleteAppConns),
    CASE_STRING(Rpc_StatConnManager_connChanged),
    CASE_STRING(Rpc_StatConnManager_connCleared),
    CASE_STRING(Rpc_StatConnManager_connIdsShifted),
    CASE_STRING(Rpc_StatConnManager_connHostsChanged),

    CASE_STRING(Rpc_PendingConnManager_decideConn),
    CASE_STRING(Rpc_PendingConnManager_allowProcess),
    CASE_STRING(Rpc_PendingConnManager_connChanged),
    CASE_STRING(Rpc_PendingConnManager_connCleared),
    CASE_STRING(Rpc_PendingConnManager_connHostsChanged),

    CASE_STRING(Rpc_ConnTrafManager_clearHistory),
    CASE_STRING(Rpc_ConnTrafManager_clearAppHistory),
    CASE_STRING(Rpc_ConnTrafManager_historyChanged),

    CASE_STRING(Rpc_ProxyManager_updateState),

    CASE_STRING(Rpc_ServiceInfoManager_trackService),
    CASE_STRING(Rpc_ServiceInfoManager_revertService),
    CASE_STRING(Rpc_ServiceInfoManager_restartService),

    CASE_STRING(Rpc_TaskManager_runTask),
    CASE_STRING(Rpc_TaskManager_abortTask),
    CASE_STRING(Rpc_TaskManager_runZonesTask),
    CASE_STRING(Rpc_TaskManager_taskStarted),
    CASE_STRING(Rpc_TaskManager_taskFinished),
    CASE_STRING(Rpc_TaskManager_appVersionUpdated),
    CASE_STRING(Rpc_TaskManager_appVersionDownloaded),
    CASE_STRING(Rpc_TaskManager_zonesDownloaded),

    CASE_STRING(Rpc_ReportManager_createReport),
    CASE_STRING(Rpc_ReportManager_removeReport),
    CASE_STRING(Rpc_ReportManager_reportCreated),

    CASE_STRING(Rpc_VirusTotalManager_checkFile),
    CASE_STRING(Rpc_VirusTotalManager_checkFinished),
};

const char *const commandString(Command cmd)
{
    return g_commandNames.value(cmd);
}

// The names in the command line
static const char *const g_cmdLineNames[] = {
    "home", // CommandMain,
    "graph", // CommandGraph,
    "filter", // CommandFilter,
    "filter-mode", // CommandFilterMode,
    "block", // CommandBlock,
    "prog", // CommandProg,
    "group", // CommandGroup,
    "conf", // CommandConf,
    "backup", // CommandBackup,
    "zone", // CommandZone,
    "rule", // CommandRule,
    "addr", // CommandAddr,
    "dns", // CommandDns,
    "period", // CommandPeriod,
    "proxy", // CommandProxy,
    "scenario", // CommandScenario,
    "simulate", // CommandSimulate,
    "conn", // CommandConn,
    "traffic", // CommandTraffic,
    "history", // CommandHistory,
    "pending", // CommandPending,
    "window", // CommandWindow,
    "ui", // CommandUi,
    "report", // CommandReport,
};

static_assert(std::size(g_cmdLineNames) == CommandReport - CommandMain + 1);

const char *commandName(Command cmd)
{
    const bool hasName = (cmd >= CommandMain && cmd <= CommandReport);

    return hasName ? g_cmdLineNames[cmd - CommandMain] : "";
}

const char *errorCodeName(ErrorCode errorCode)
{
    // Sync with enum ErrorCode
    static const char *const names[] = {
        "", // None
        "failed",
        "unknown_command",
        "invalid_argument",
        "not_found",
        "ambiguous",
        "already_exists",
        "password_required",
        "not_confirmed",
        "read_only",
        "disabled",
        "not_running",
        "timeout",
        "too_large",
    };
    static_assert(std::size(names) == ErrorCodeCount);

    // Not sent by an older instance
    const bool isKnown = (errorCode > ErrorNone && errorCode < ErrorCodeCount);

    return names[isKnown ? errorCode : ErrorFailed];
}

Command commandByName(const QString &name)
{
    for (int cmd = CommandMain; cmd <= CommandReport; ++cmd) {
        if (name == QLatin1String(commandName(Command(cmd))))
            return Command(cmd);
    }

    return CommandNone;
}

static const QHash<RpcManager, const char *> g_managerNames = {
    CASE_STRING(Rpc_NoneManager),
    CASE_STRING(Rpc_ActivityManager),
    CASE_STRING(Rpc_AppInfoManager),
    CASE_STRING(Rpc_AutoUpdateManager),
    CASE_STRING(Rpc_ConfManager),
    CASE_STRING(Rpc_ConfAppManager),
    CASE_STRING(Rpc_ConfPublisherManager),
    CASE_STRING(Rpc_ConfRuleManager),
    CASE_STRING(Rpc_ConfZoneManager),
    CASE_STRING(Rpc_ConfGroupManager),
    CASE_STRING(Rpc_ConfSpeedLimitManager),
    CASE_STRING(Rpc_ConfProxyManager),
    CASE_STRING(Rpc_ConfBindManager),
    CASE_STRING(Rpc_ConfScenarioManager),
    CASE_STRING(Rpc_ConfTimePeriodManager),
    CASE_STRING(Rpc_DnsManager),
    CASE_STRING(Rpc_DriverManager),
    CASE_STRING(Rpc_QuotaManager),
    CASE_STRING(Rpc_StatManager),
    CASE_STRING(Rpc_StatConnManager),
    CASE_STRING(Rpc_PendingConnManager),
    CASE_STRING(Rpc_ConnTrafManager),
    CASE_STRING(Rpc_ProxyManager),
    CASE_STRING(Rpc_ServiceInfoManager),
    CASE_STRING(Rpc_TaskManager),
    CASE_STRING(Rpc_ReportManager),
    CASE_STRING(Rpc_VirusTotalManager),
};

const char *const rpcManagerString(RpcManager rpcManager)
{
    return g_managerNames.value(rpcManager);
}

static const RpcManager g_commandManagers[] = {
    Rpc_NoneManager, // CommandNone = 0,

    Rpc_NoneManager, // CommandMain,
    Rpc_NoneManager, // CommandGraph,
    Rpc_NoneManager, // CommandFilter,
    Rpc_NoneManager, // CommandFilterMode,
    Rpc_NoneManager, // CommandBlock,
    Rpc_NoneManager, // CommandProg,
    Rpc_NoneManager, // CommandGroup,
    Rpc_NoneManager, // CommandConf,
    Rpc_NoneManager, // CommandBackup,
    Rpc_NoneManager, // CommandZone,
    Rpc_NoneManager, // CommandRule,
    Rpc_NoneManager, // CommandAddr,
    Rpc_NoneManager, // CommandDns,
    Rpc_NoneManager, // CommandPeriod,
    Rpc_NoneManager, // CommandProxy,
    Rpc_NoneManager, // CommandScenario,
    Rpc_NoneManager, // CommandSimulate,
    Rpc_NoneManager, // CommandConn,
    Rpc_NoneManager, // CommandTraffic,
    Rpc_NoneManager, // CommandHistory,
    Rpc_NoneManager, // CommandPending,
    Rpc_NoneManager, // CommandWindow,
    Rpc_NoneManager, // CommandUi,
    Rpc_NoneManager, // CommandReport,

    Rpc_NoneManager, // Rpc_Result_Ok,
    Rpc_NoneManager, // Rpc_Result_Error,
    Rpc_NoneManager, // Rpc_Result_PasswordWait,

    Rpc_NoneManager, // Rpc_RpcManager_initClient,

    Rpc_ActivityManager, // Rpc_ActivityManager_changed,

    Rpc_AppInfoManager, // Rpc_AppInfoManager_lookupAppInfo,
    Rpc_AppInfoManager, // Rpc_AppInfoManager_checkLookupInfoFinished,
    Rpc_AppInfoManager, // Rpc_AppInfoManager_lookupContentHash,
    Rpc_AppInfoManager, // Rpc_AppInfoManager_lookupContentHashFinished,

    Rpc_AutoUpdateManager, // Rpc_AutoUpdateManager_startDownload,
    Rpc_AutoUpdateManager, // Rpc_AutoUpdateManager_runInstaller,
    Rpc_AutoUpdateManager, // Rpc_AutoUpdateManager_updateState,
    Rpc_AutoUpdateManager, // Rpc_AutoUpdateManager_restartClients,

    Rpc_ConfManager, // Rpc_ConfManager_saveVariant,
    Rpc_ConfManager, // Rpc_ConfManager_exportMasterBackup,
    Rpc_ConfManager, // Rpc_ConfManager_importMasterBackup,
    Rpc_ConfManager, // Rpc_ConfManager_checkPassword,
    Rpc_ConfManager, // Rpc_ConfManager_simulateConn,
    Rpc_ConfManager, // Rpc_ConfManager_confChanged,
    Rpc_ConfManager, // Rpc_ConfManager_imported,

    Rpc_ConfAppManager, // Rpc_ConfAppManager_addOrUpdateAppPath,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_addOrUpdateApp,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppName,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_acceptAppFileChanges,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_deleteApps,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_clearAlerts,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_purgeApps,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppsBlocked,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppsTimer,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppsGroup,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_addAppsRule,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppsProxy,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateAppsBind,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_importAppsBackup,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_updateDriverConf,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_appEndTimesUpdated,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_appAlerted,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_appsChanged,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_appUpdated,
    Rpc_ConfAppManager, // Rpc_ConfAppManager_appDeleted,

    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_addPublisher,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_updatePublisherRoots,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_deletePublisher,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_addTrustedPublisher,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_updateTrustedPublisherEnabled,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_deleteTrustedPublisher,
    Rpc_ConfPublisherManager, // Rpc_ConfPublisherManager_publishersChanged,

    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_addOrUpdateRule,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_deleteRule,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_updateRuleName,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_updateRuleEnabled,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_updateRuleText,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_addDefaultPresetRules,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_ruleAdded,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_ruleRemoved,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_ruleUpdated,
    Rpc_ConfRuleManager, // Rpc_ConfRuleManager_trayMenuUpdated,

    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_addOrUpdateZone,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_deleteZone,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_updateZoneName,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_updateZoneEnabled,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_zoneAdded,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_zoneRemoved,
    Rpc_ConfZoneManager, // Rpc_ConfZoneManager_zoneUpdated,

    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_addOrUpdateGroup,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_deleteGroup,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_updateGroupName,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_updateGroupEnabled,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_groupAdded,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_groupRemoved,
    Rpc_ConfGroupManager, // Rpc_ConfGroupManager_groupUpdated,

    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_addOrUpdateSpeedLimit,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_deleteSpeedLimit,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_updateSpeedLimitName,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_updateSpeedLimitEnabled,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_speedLimitAdded,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_speedLimitRemoved,
    Rpc_ConfSpeedLimitManager, // Rpc_ConfSpeedLimitManager_speedLimitUpdated,

    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_addOrUpdateProxy,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_deleteProxy,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_updateProxyName,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_proxyAdded,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_proxyRemoved,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_proxyUpdated,
    Rpc_ConfProxyManager, // Rpc_ConfProxyManager_proxyRenamed,

    Rpc_ConfBindManager, // Rpc_ConfBindManager_addOrUpdateBind,
    Rpc_ConfBindManager, // Rpc_ConfBindManager_deleteBind,
    Rpc_ConfBindManager, // Rpc_ConfBindManager_bindAdded,
    Rpc_ConfBindManager, // Rpc_ConfBindManager_bindRemoved,
    Rpc_ConfBindManager, // Rpc_ConfBindManager_bindUpdated,

    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_addScenario,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_updateScenario,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_deleteScenario,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_switchScenario,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_scenarioAdded,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_scenarioRemoved,
    Rpc_ConfScenarioManager, // Rpc_ConfScenarioManager_scenarioUpdated,

    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_addOrUpdateTimePeriod,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_deleteTimePeriod,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_updateTimePeriodName,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_updateTimePeriodEnabled,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_timePeriodAdded,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_timePeriodRemoved,
    Rpc_ConfTimePeriodManager, // Rpc_ConfTimePeriodManager_timePeriodUpdated,

    Rpc_DnsManager, // Rpc_DnsManager_updateState,
    Rpc_DnsManager, // Rpc_DnsManager_testServers,
    Rpc_DnsManager, // Rpc_DnsManager_serverTested,

    Rpc_DriverManager, // Rpc_DriverManager_updateState,
    Rpc_DriverManager, // Rpc_DriverManager_readSpeedLimitStatus,

    Rpc_QuotaManager, // Rpc_QuotaManager_alert,

    Rpc_StatManager, // Rpc_StatManager_flushMasterTraffic,
    Rpc_StatManager, // Rpc_StatManager_deleteStatApp,
    Rpc_StatManager, // Rpc_StatManager_resetAppTrafTotals,
    Rpc_StatManager, // Rpc_StatManager_exportMasterBackup,
    Rpc_StatManager, // Rpc_StatManager_importMasterBackup,
    Rpc_StatManager, // Rpc_StatManager_clearTraffic,
    Rpc_StatManager, // Rpc_StatManager_trafficCleared,
    Rpc_StatManager, // Rpc_StatManager_appStatRemoved,
    Rpc_StatManager, // Rpc_StatManager_appCreated,
    Rpc_StatManager, // Rpc_StatManager_appUpdated,
    Rpc_StatManager, // Rpc_StatManager_trafficAdded,
    Rpc_StatManager, // Rpc_StatManager_appTrafTotalsResetted,

    Rpc_StatConnManager, // Rpc_StatConnManager_deleteConn,
    Rpc_StatConnManager, // Rpc_StatConnManager_deleteConns,
    Rpc_StatConnManager, // Rpc_StatConnManager_deleteAppConns,
    Rpc_StatConnManager, // Rpc_StatConnManager_connChanged,
    Rpc_StatConnManager, // Rpc_StatConnManager_connCleared,
    Rpc_StatConnManager, // Rpc_StatConnManager_connIdsShifted,
    Rpc_StatConnManager, // Rpc_StatConnManager_connHostsChanged,

    Rpc_PendingConnManager, // Rpc_PendingConnManager_decideConn,
    Rpc_PendingConnManager, // Rpc_PendingConnManager_allowProcess,
    Rpc_PendingConnManager, // Rpc_PendingConnManager_connChanged,
    Rpc_PendingConnManager, // Rpc_PendingConnManager_connCleared,
    Rpc_PendingConnManager, // Rpc_PendingConnManager_connHostsChanged,

    Rpc_ConnTrafManager, // Rpc_ConnTrafManager_clearHistory,
    Rpc_ConnTrafManager, // Rpc_ConnTrafManager_clearAppHistory,
    Rpc_ConnTrafManager, // Rpc_ConnTrafManager_historyChanged,

    Rpc_ProxyManager, // Rpc_ProxyManager_updateState,

    Rpc_ServiceInfoManager, // Rpc_ServiceInfoManager_trackService,
    Rpc_ServiceInfoManager, // Rpc_ServiceInfoManager_revertService,
    Rpc_ServiceInfoManager, // Rpc_ServiceInfoManager_restartService,

    Rpc_TaskManager, // Rpc_TaskManager_runTask,
    Rpc_TaskManager, // Rpc_TaskManager_abortTask,
    Rpc_TaskManager, // Rpc_TaskManager_runZonesTask,
    Rpc_TaskManager, // Rpc_TaskManager_taskStarted,
    Rpc_TaskManager, // Rpc_TaskManager_taskFinished,
    Rpc_TaskManager, // Rpc_TaskManager_appVersionUpdated,
    Rpc_TaskManager, // Rpc_TaskManager_appVersionDownloaded,
    Rpc_TaskManager, // Rpc_TaskManager_zonesDownloaded,

    Rpc_ReportManager, // Rpc_ReportManager_createReport,
    Rpc_ReportManager, // Rpc_ReportManager_removeReport,
    Rpc_ReportManager, // Rpc_ReportManager_reportCreated,

    Rpc_VirusTotalManager, // Rpc_VirusTotalManager_checkFile,
    Rpc_VirusTotalManager, // Rpc_VirusTotalManager_checkFinished,
};

static_assert(std::size(g_commandManagers) == CommandCount);

RpcManager managerByCommand(Command cmd)
{
    return g_commandManagers[cmd];
}

static const qint8 g_commandValidations[] = {
    0, // CommandNone = 0,

    0, // CommandMain,
    0, // CommandGraph,
    0, // CommandFilter,
    0, // CommandFilterMode,
    0, // CommandBlock,
    0, // CommandProg,
    0, // CommandGroup,
    0, // CommandConf,
    0, // CommandBackup,
    0, // CommandZone,
    0, // CommandRule,
    0, // CommandAddr,
    0, // CommandDns,
    0, // CommandPeriod,
    0, // CommandProxy,
    0, // CommandScenario,
    0, // CommandSimulate,
    0, // CommandConn,
    0, // CommandTraffic,
    0, // CommandHistory,
    0, // CommandPending,
    0, // CommandWindow,
    0, // CommandUi,
    0, // CommandReport,

    0, // Rpc_Result_Ok,
    0, // Rpc_Result_Error,
    0, // Rpc_Result_PasswordWait,

    0, // Rpc_RpcManager_initClient,

    0, // Rpc_ActivityManager_changed,

    true, // Rpc_AppInfoManager_lookupAppInfo,
    0, // Rpc_AppInfoManager_checkLookupInfoFinished,
    true, // Rpc_AppInfoManager_lookupContentHash,
    0, // Rpc_AppInfoManager_lookupContentHashFinished,

    true, // Rpc_AutoUpdateManager_startDownload,
    true, // Rpc_AutoUpdateManager_runInstaller,
    0, // Rpc_AutoUpdateManager_updateState,
    0, // Rpc_AutoUpdateManager_restartClients,

    true, // Rpc_ConfManager_saveVariant,
    true, // Rpc_ConfManager_exportMasterBackup,
    true, // Rpc_ConfManager_importMasterBackup,
    0, // Rpc_ConfManager_checkPassword,
    true, // Rpc_ConfManager_simulateConn,
    0, // Rpc_ConfManager_confChanged,
    0, // Rpc_ConfManager_imported,

    true, // Rpc_ConfAppManager_addOrUpdateAppPath,
    true, // Rpc_ConfAppManager_addOrUpdateApp,
    true, // Rpc_ConfAppManager_updateAppName,
    true, // Rpc_ConfAppManager_acceptAppFileChanges,
    true, // Rpc_ConfAppManager_deleteApps,
    true, // Rpc_ConfAppManager_clearAlerts,
    true, // Rpc_ConfAppManager_purgeApps,
    true, // Rpc_ConfAppManager_updateAppsBlocked,
    true, // Rpc_ConfAppManager_updateAppsTimer,
    true, // Rpc_ConfAppManager_updateAppsGroup,
    true, // Rpc_ConfAppManager_addAppsRule,
    true, // Rpc_ConfAppManager_updateAppsProxy,
    true, // Rpc_ConfAppManager_updateAppsBind,
    true, // Rpc_ConfAppManager_importAppsBackup,
    true, // Rpc_ConfAppManager_updateDriverConf,
    0, // Rpc_ConfAppManager_appEndTimesUpdated,
    0, // Rpc_ConfAppManager_appAlerted,
    0, // Rpc_ConfAppManager_appsChanged,
    0, // Rpc_ConfAppManager_appUpdated,
    0, // Rpc_ConfAppManager_appDeleted,

    true, // Rpc_ConfPublisherManager_addPublisher,
    true, // Rpc_ConfPublisherManager_updatePublisherRoots,
    true, // Rpc_ConfPublisherManager_deletePublisher,
    true, // Rpc_ConfPublisherManager_addTrustedPublisher,
    true, // Rpc_ConfPublisherManager_updateTrustedPublisherEnabled,
    true, // Rpc_ConfPublisherManager_deleteTrustedPublisher,
    0, // Rpc_ConfPublisherManager_publishersChanged,

    true, // Rpc_ConfRuleManager_addOrUpdateRule,
    true, // Rpc_ConfRuleManager_deleteRule,
    true, // Rpc_ConfRuleManager_updateRuleName,
    true, // Rpc_ConfRuleManager_updateRuleEnabled,
    true, // Rpc_ConfRuleManager_updateRuleText,
    true, // Rpc_ConfRuleManager_addDefaultPresetRules,
    0, // Rpc_ConfRuleManager_ruleAdded,
    0, // Rpc_ConfRuleManager_ruleRemoved,
    0, // Rpc_ConfRuleManager_ruleUpdated,
    0, // Rpc_ConfRuleManager_trayMenuUpdated,

    true, // Rpc_ConfZoneManager_addOrUpdateZone,
    true, // Rpc_ConfZoneManager_deleteZone,
    true, // Rpc_ConfZoneManager_updateZoneName,
    true, // Rpc_ConfZoneManager_updateZoneEnabled,
    0, // Rpc_ConfZoneManager_zoneAdded,
    0, // Rpc_ConfZoneManager_zoneRemoved,
    0, // Rpc_ConfZoneManager_zoneUpdated,

    true, // Rpc_ConfGroupManager_addOrUpdateGroup,
    true, // Rpc_ConfGroupManager_deleteGroup,
    true, // Rpc_ConfGroupManager_updateGroupName,
    true, // Rpc_ConfGroupManager_updateGroupEnabled,
    0, // Rpc_ConfGroupManager_groupAdded,
    0, // Rpc_ConfGroupManager_groupRemoved,
    0, // Rpc_ConfGroupManager_groupUpdated,

    true, // Rpc_ConfSpeedLimitManager_addOrUpdateSpeedLimit,
    true, // Rpc_ConfSpeedLimitManager_deleteSpeedLimit,
    true, // Rpc_ConfSpeedLimitManager_updateSpeedLimitName,
    true, // Rpc_ConfSpeedLimitManager_updateSpeedLimitEnabled,
    0, // Rpc_ConfSpeedLimitManager_speedLimitAdded,
    0, // Rpc_ConfSpeedLimitManager_speedLimitRemoved,
    0, // Rpc_ConfSpeedLimitManager_speedLimitUpdated,

    true, // Rpc_ConfProxyManager_addOrUpdateProxy,
    true, // Rpc_ConfProxyManager_deleteProxy,
    true, // Rpc_ConfProxyManager_updateProxyName,
    0, // Rpc_ConfProxyManager_proxyAdded,
    0, // Rpc_ConfProxyManager_proxyRemoved,
    0, // Rpc_ConfProxyManager_proxyUpdated,
    0, // Rpc_ConfProxyManager_proxyRenamed,

    true, // Rpc_ConfBindManager_addOrUpdateBind,
    true, // Rpc_ConfBindManager_deleteBind,
    0, // Rpc_ConfBindManager_bindAdded,
    0, // Rpc_ConfBindManager_bindRemoved,
    0, // Rpc_ConfBindManager_bindUpdated,

    true, // Rpc_ConfScenarioManager_addScenario,
    true, // Rpc_ConfScenarioManager_updateScenario,
    true, // Rpc_ConfScenarioManager_deleteScenario,
    true, // Rpc_ConfScenarioManager_switchScenario,
    0, // Rpc_ConfScenarioManager_scenarioAdded,
    0, // Rpc_ConfScenarioManager_scenarioRemoved,
    0, // Rpc_ConfScenarioManager_scenarioUpdated,

    true, // Rpc_ConfTimePeriodManager_addOrUpdateTimePeriod,
    true, // Rpc_ConfTimePeriodManager_deleteTimePeriod,
    true, // Rpc_ConfTimePeriodManager_updateTimePeriodName,
    true, // Rpc_ConfTimePeriodManager_updateTimePeriodEnabled,
    0, // Rpc_ConfTimePeriodManager_timePeriodAdded,
    0, // Rpc_ConfTimePeriodManager_timePeriodRemoved,
    0, // Rpc_ConfTimePeriodManager_timePeriodUpdated,

    0, // Rpc_DnsManager_updateState,
    true, // Rpc_DnsManager_testServers,
    0, // Rpc_DnsManager_serverTested,

    0, // Rpc_DriverManager_updateState,
    0, // Rpc_DriverManager_readSpeedLimitStatus,

    0, // Rpc_QuotaManager_alert,

    0, // Rpc_StatManager_flushMasterTraffic,
    true, // Rpc_StatManager_deleteStatApp,
    true, // Rpc_StatManager_resetAppTrafTotals,
    true, // Rpc_StatManager_exportMasterBackup,
    true, // Rpc_StatManager_importMasterBackup,
    true, // Rpc_StatManager_clearTraffic,
    0, // Rpc_StatManager_trafficCleared,
    0, // Rpc_StatManager_appStatRemoved,
    0, // Rpc_StatManager_appCreated,
    0, // Rpc_StatManager_appUpdated,
    0, // Rpc_StatManager_trafficAdded,
    0, // Rpc_StatManager_appTrafTotalsResetted,

    true, // Rpc_StatConnManager_deleteConn,
    true, // Rpc_StatConnManager_deleteConns,
    true, // Rpc_StatConnManager_deleteAppConns,
    0, // Rpc_StatConnManager_connChanged,
    0, // Rpc_StatConnManager_connCleared,
    0, // Rpc_StatConnManager_connIdsShifted,
    0, // Rpc_StatConnManager_connHostsChanged,

    true, // Rpc_PendingConnManager_decideConn,
    true, // Rpc_PendingConnManager_allowProcess,
    0, // Rpc_PendingConnManager_connChanged,
    0, // Rpc_PendingConnManager_connCleared,
    0, // Rpc_PendingConnManager_connHostsChanged,

    true, // Rpc_ConnTrafManager_clearHistory,
    true, // Rpc_ConnTrafManager_clearAppHistory,
    0, // Rpc_ConnTrafManager_historyChanged,

    0, // Rpc_ProxyManager_updateState,

    true, // Rpc_ServiceInfoManager_trackService,
    true, // Rpc_ServiceInfoManager_revertService,
    true, // Rpc_ServiceInfoManager_restartService,

    true, // Rpc_TaskManager_runTask,
    true, // Rpc_TaskManager_abortTask,
    true, // Rpc_TaskManager_runZonesTask,
    0, // Rpc_TaskManager_taskStarted,
    0, // Rpc_TaskManager_taskFinished,
    0, // Rpc_TaskManager_appVersionUpdated,
    0, // Rpc_TaskManager_appVersionDownloaded,
    0, // Rpc_TaskManager_zonesDownloaded,

    true, // Rpc_ReportManager_createReport,
    0, // Rpc_ReportManager_removeReport,
    0, // Rpc_ReportManager_reportCreated,

    true, // Rpc_VirusTotalManager_checkFile,
    0, // Rpc_VirusTotalManager_checkFinished,
};

static_assert(std::size(g_commandValidations) == CommandCount);

bool commandRequiresValidation(Command cmd)
{
    return g_commandValidations[cmd];
}

QDebug operator<<(QDebug debug, Command cmd)
{
    debug << commandString(cmd);
    return debug;
}

QDebug operator<<(QDebug debug, RpcManager rpcManager)
{
    debug << rpcManagerString(rpcManager);
    return debug;
}

}
