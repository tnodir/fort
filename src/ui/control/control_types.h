#ifndef CONTROL_TYPES_H
#define CONTROL_TYPES_H

#include <QObject>
#include <QVariant>

class ControlWorker;

namespace Control {

enum Command : quint8 {
    CommandNone = 0,

    CommandMain,
    CommandGraph,
    CommandFilter,
    CommandFilterMode,
    CommandBlock,
    CommandProg,
    CommandGroup,
    CommandConf,
    CommandBackup,
    CommandZone,
    CommandRule,
    CommandAddr,
    CommandDns,
    CommandPeriod,
    CommandProxy,
    CommandScenario,
    CommandSimulate,
    CommandConn,
    CommandTraffic,
    CommandHistory,
    CommandPending,
    CommandWindow,
    CommandUi,
    CommandReport,

    Rpc_Result_Ok,
    Rpc_Result_Error,
    Rpc_Result_PasswordWait, // the result comes after the password dialog

    Rpc_RpcManager_initClient,

    Rpc_ActivityManager_changed,

    Rpc_AppInfoManager_lookupAppInfo,
    Rpc_AppInfoManager_checkLookupInfoFinished,
    Rpc_AppInfoManager_lookupContentHash,
    Rpc_AppInfoManager_lookupContentHashFinished,

    Rpc_AutoUpdateManager_startDownload,
    Rpc_AutoUpdateManager_runInstaller,
    Rpc_AutoUpdateManager_updateState,
    Rpc_AutoUpdateManager_restartClients,

    Rpc_ConfManager_saveVariant,
    Rpc_ConfManager_exportMasterBackup,
    Rpc_ConfManager_importMasterBackup,
    Rpc_ConfManager_checkPassword,
    Rpc_ConfManager_simulateConn,
    Rpc_ConfManager_confChanged,
    Rpc_ConfManager_imported,

    Rpc_ConfAppManager_addOrUpdateAppPath,
    Rpc_ConfAppManager_addOrUpdateApp,
    Rpc_ConfAppManager_updateAppName,
    Rpc_ConfAppManager_acceptAppFileChanges,
    Rpc_ConfAppManager_deleteApps,
    Rpc_ConfAppManager_clearAlerts,
    Rpc_ConfAppManager_purgeApps,
    Rpc_ConfAppManager_updateAppsBlocked,
    Rpc_ConfAppManager_updateAppsTimer,
    Rpc_ConfAppManager_updateAppsGroup,
    Rpc_ConfAppManager_addAppsRule,
    Rpc_ConfAppManager_updateAppsProxy,
    Rpc_ConfAppManager_updateAppsBind,
    Rpc_ConfAppManager_importAppsBackup,
    Rpc_ConfAppManager_updateDriverConf,
    Rpc_ConfAppManager_appEndTimesUpdated,
    Rpc_ConfAppManager_appAlerted,
    Rpc_ConfAppManager_appsChanged,
    Rpc_ConfAppManager_appUpdated,
    Rpc_ConfAppManager_appDeleted,

    Rpc_ConfPublisherManager_addPublisher,
    Rpc_ConfPublisherManager_updatePublisherRoots,
    Rpc_ConfPublisherManager_deletePublisher,
    Rpc_ConfPublisherManager_addTrustedPublisher,
    Rpc_ConfPublisherManager_updateTrustedPublisherEnabled,
    Rpc_ConfPublisherManager_deleteTrustedPublisher,
    Rpc_ConfPublisherManager_publishersChanged,

    Rpc_ConfRuleManager_addOrUpdateRule,
    Rpc_ConfRuleManager_deleteRule,
    Rpc_ConfRuleManager_updateRuleName,
    Rpc_ConfRuleManager_updateRuleEnabled,
    Rpc_ConfRuleManager_updateRuleText,
    Rpc_ConfRuleManager_addDefaultPresetRules,
    Rpc_ConfRuleManager_ruleAdded,
    Rpc_ConfRuleManager_ruleRemoved,
    Rpc_ConfRuleManager_ruleUpdated,
    Rpc_ConfRuleManager_trayMenuUpdated,

    Rpc_ConfZoneManager_addOrUpdateZone,
    Rpc_ConfZoneManager_deleteZone,
    Rpc_ConfZoneManager_updateZoneName,
    Rpc_ConfZoneManager_updateZoneEnabled,
    Rpc_ConfZoneManager_zoneAdded,
    Rpc_ConfZoneManager_zoneRemoved,
    Rpc_ConfZoneManager_zoneUpdated,

    Rpc_ConfGroupManager_addOrUpdateGroup,
    Rpc_ConfGroupManager_deleteGroup,
    Rpc_ConfGroupManager_updateGroupName,
    Rpc_ConfGroupManager_updateGroupEnabled,
    Rpc_ConfGroupManager_groupAdded,
    Rpc_ConfGroupManager_groupRemoved,
    Rpc_ConfGroupManager_groupUpdated,

    Rpc_ConfSpeedLimitManager_addOrUpdateSpeedLimit,
    Rpc_ConfSpeedLimitManager_deleteSpeedLimit,
    Rpc_ConfSpeedLimitManager_updateSpeedLimitName,
    Rpc_ConfSpeedLimitManager_updateSpeedLimitEnabled,
    Rpc_ConfSpeedLimitManager_speedLimitAdded,
    Rpc_ConfSpeedLimitManager_speedLimitRemoved,
    Rpc_ConfSpeedLimitManager_speedLimitUpdated,

    Rpc_ConfProxyManager_addOrUpdateProxy,
    Rpc_ConfProxyManager_deleteProxy,
    Rpc_ConfProxyManager_updateProxyName,
    Rpc_ConfProxyManager_proxyAdded,
    Rpc_ConfProxyManager_proxyRemoved,
    Rpc_ConfProxyManager_proxyUpdated,
    Rpc_ConfProxyManager_proxyRenamed,

    Rpc_ConfBindManager_addOrUpdateBind,
    Rpc_ConfBindManager_deleteBind,
    Rpc_ConfBindManager_bindAdded,
    Rpc_ConfBindManager_bindRemoved,
    Rpc_ConfBindManager_bindUpdated,

    Rpc_ConfScenarioManager_addScenario,
    Rpc_ConfScenarioManager_updateScenario,
    Rpc_ConfScenarioManager_deleteScenario,
    Rpc_ConfScenarioManager_switchScenario,
    Rpc_ConfScenarioManager_scenarioAdded,
    Rpc_ConfScenarioManager_scenarioRemoved,
    Rpc_ConfScenarioManager_scenarioUpdated,

    Rpc_ConfTimePeriodManager_addOrUpdateTimePeriod,
    Rpc_ConfTimePeriodManager_deleteTimePeriod,
    Rpc_ConfTimePeriodManager_updateTimePeriodName,
    Rpc_ConfTimePeriodManager_updateTimePeriodEnabled,
    Rpc_ConfTimePeriodManager_timePeriodAdded,
    Rpc_ConfTimePeriodManager_timePeriodRemoved,
    Rpc_ConfTimePeriodManager_timePeriodUpdated,

    Rpc_DnsManager_updateState,
    Rpc_DnsManager_testServers,
    Rpc_DnsManager_serverTested,

    Rpc_DriverManager_updateState,
    Rpc_DriverManager_readSpeedLimitStatus,

    Rpc_QuotaManager_alert,

    Rpc_StatManager_flushMasterTraffic,
    Rpc_StatManager_deleteStatApp,
    Rpc_StatManager_resetAppTrafTotals,
    Rpc_StatManager_exportMasterBackup,
    Rpc_StatManager_importMasterBackup,
    Rpc_StatManager_clearTraffic,
    Rpc_StatManager_trafficCleared,
    Rpc_StatManager_appStatRemoved,
    Rpc_StatManager_appCreated,
    Rpc_StatManager_appUpdated,
    Rpc_StatManager_trafficAdded,
    Rpc_StatManager_appTrafTotalsResetted,

    Rpc_StatConnManager_deleteConn,
    Rpc_StatConnManager_deleteConns,
    Rpc_StatConnManager_deleteAppConns,
    Rpc_StatConnManager_connChanged,
    Rpc_StatConnManager_connCleared,
    Rpc_StatConnManager_connIdsShifted,
    Rpc_StatConnManager_connHostsChanged,

    Rpc_PendingConnManager_decideConn,
    Rpc_PendingConnManager_allowProcess,
    Rpc_PendingConnManager_connChanged,
    Rpc_PendingConnManager_connCleared,
    Rpc_PendingConnManager_connHostsChanged,

    Rpc_ConnTrafManager_clearHistory,
    Rpc_ConnTrafManager_clearAppHistory,
    Rpc_ConnTrafManager_historyChanged,

    Rpc_ProxyManager_updateState,

    Rpc_ServiceInfoManager_trackService,
    Rpc_ServiceInfoManager_revertService,
    Rpc_ServiceInfoManager_restartService,

    Rpc_TaskManager_runTask,
    Rpc_TaskManager_abortTask,
    Rpc_TaskManager_runZonesTask,
    Rpc_TaskManager_taskStarted,
    Rpc_TaskManager_taskFinished,
    Rpc_TaskManager_appVersionUpdated,
    Rpc_TaskManager_appVersionDownloaded,
    Rpc_TaskManager_zonesDownloaded,

    Rpc_ReportManager_createReport,
    Rpc_ReportManager_removeReport,
    Rpc_ReportManager_reportCreated,

    Rpc_VirusTotalManager_checkFile,
    Rpc_VirusTotalManager_checkFinished,

    CommandCount
};

enum CmdLineMode : qint8 {
    CmdLineFull = 0,
    CmdLineConfirmed, // each changing command is confirmed, the reading ones need no password
    CmdLineReadOnly, // the changing commands are rejected, the reading ones need no password
    CmdLineDisabled,
    CmdLineModeCount
};

enum CommandResult : qint8 {
    CommandResultNone = 0,
    CommandResultBase = 70,
    CommandResultError = 99,
};

// The reason of a failed command
enum ErrorCode : qint8 {
    ErrorNone = 0,
    ErrorFailed,
    ErrorUnknownCommand,
    ErrorInvalidArgument,
    ErrorNotFound,
    ErrorAmbiguous,
    ErrorAlreadyExists,
    ErrorPasswordRequired,
    ErrorNotConfirmed,
    ErrorReadOnly,
    ErrorDisabled,
    ErrorNotRunning,
    ErrorTimeout,
    ErrorTooLarge,
    ErrorCodeCount
};

enum RpcManager : qint8 {
    Rpc_NoneManager = 0,
    Rpc_ActivityManager,
    Rpc_AppInfoManager,
    Rpc_AutoUpdateManager,
    Rpc_ConfManager,
    Rpc_ConfAppManager,
    Rpc_ConfPublisherManager,
    Rpc_ConfRuleManager,
    Rpc_ConfZoneManager,
    Rpc_ConfGroupManager,
    Rpc_ConfSpeedLimitManager,
    Rpc_ConfProxyManager,
    Rpc_ConfBindManager,
    Rpc_ConfScenarioManager,
    Rpc_ConfTimePeriodManager,
    Rpc_DnsManager,
    Rpc_DriverManager,
    Rpc_QuotaManager,
    Rpc_StatManager,
    Rpc_StatConnManager,
    Rpc_PendingConnManager,
    Rpc_ConnTrafManager,
    Rpc_ProxyManager,
    Rpc_ServiceInfoManager,
    Rpc_TaskManager,
    Rpc_ReportManager,
    Rpc_VirusTotalManager,
};

}

struct ProcessCommandArgs
{
    ControlWorker *worker = nullptr;
    const Control::Command command = Control::CommandNone;
    const quint32 requestId = 0;
    const QVariantList &args;
};

struct ProcessCommandResult
{
    bool ok : 1 = false;
    bool isSendResult : 1 = false;
    bool isResultDeferred : 1 = false; // the command sends its result later itself
    bool isReadOnly : 1 = false; // the command only reads
    bool isJson : 1 = false;

    Control::CmdLineMode cmdLineMode = Control::CmdLineFull;
    Control::CommandResult commandResult = Control::CommandResultNone;
    Control::ErrorCode errorCode = Control::ErrorNone;
    QVariantList args;
    QString errorMessage;
    QString hint; // what to do about the error
    QStringList warnings; // of the successful command without an output
};

using processCommand_func = bool (*)(const ProcessCommandArgs &p, ProcessCommandResult &r);

#endif // CONTROL_TYPES_H
