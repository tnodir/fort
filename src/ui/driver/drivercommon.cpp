#include "drivercommon.h"

#include <common/fort_wildmatch.h>
#include <common/fortconf.h>
#include <common/fortconf_app.h>
#include <common/fortconf_bind.h>
#include <common/fortconf_conn.h>
#include <common/fortconf_proxy.h>
#include <common/fortconf_valid.h>
#include <common/fortioctl.h>
#include <common/fortlog.h>
#include <common/fortprov.h>
#include <util/fileutil.h>

namespace {

PCFORT_CONF_ADDR_LIST confAddrList(const void *drvConf, bool included, int addrGroupIndex)
{
    PCFORT_CONF conf = (PCFORT_CONF) drvConf;
    PCFORT_CONF_ADDR_GROUP addr_group = fort_conf_addr_group_ref(conf, addrGroupIndex);

    const bool is_empty = included ? addr_group->include_is_empty : addr_group->exclude_is_empty;
    if (is_empty)
        return nullptr;

    return included ? fort_conf_addr_group_include_list_ref(addr_group)
                    : fort_conf_addr_group_exclude_list_ref(addr_group);
}

using DriverCommon::ConnFilterConf;

const ConnFilterConf *connFilterConf(void *ctx)
{
    return static_cast<const ConnFilterConf *>(ctx);
}

// The Rules must be present
FORT_CONF_RULES_RT connFilterRulesRt(const ConnFilterConf &cf)
{
    PCFORT_CONF_IO conf_io = PCFORT_CONF_IO(cf.drvConfIo);
    PCFORT_CONF_RULES rules = PCFORT_CONF_RULES(cf.drvRules);
    PCFORT_CONF_ZONES zones = PCFORT_CONF_ZONES(cf.drvZones);

    const UINT64 active_periods_mask = conf_io ? conf_io->periods.active_mask : 0;

    return fort_conf_rules_rt_make(rules, zones, active_periods_mask);
}

BOOL connZonesIpIncluded(void *ctx, PCFORT_CONF_META_CONN conn, UCHAR *zone_id, UINT32 zones_mask)
{
    PCFORT_CONF_ZONES zones = PCFORT_CONF_ZONES(connFilterConf(ctx)->drvZones);
    if (zones == nullptr)
        return false;

    return fort_conf_zones_ip_included(zones, conn, zone_id, zones_mask);
}

BOOL connZonesConnFiltered(
        void *ctx, PCFORT_CONF_META_CONN conn, PFORT_CONF_ZONES_CONN_FILTERED_OPT opt)
{
    PCFORT_CONF_ZONES zones = PCFORT_CONF_ZONES(connFilterConf(ctx)->drvZones);
    if (zones == nullptr)
        return false;

    return fort_conf_zones_conn_filtered(zones, conn, opt, /*fast_check=*/TRUE);
}

BOOL connAppRuleConnFiltered(void *ctx, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    const ConnFilterConf *cf = connFilterConf(ctx);

    const FORT_CONF_RULES_RT rules_rt =
            (cf->drvRules != nullptr) ? connFilterRulesRt(*cf) : FORT_CONF_RULES_RT {};

    return fort_conf_app_rule_conn_filtered(&rules_rt, conn, rule);
}

BOOL connRulesGlobConnFiltered(void *ctx, PFORT_CONF_META_CONN conn, BOOL is_post)
{
    const ConnFilterConf *cf = connFilterConf(ctx);
    if (cf->drvRules == nullptr)
        return FALSE;

    const FORT_CONF_RULES_RT rules_rt = connFilterRulesRt(*cf);

    return fort_conf_rules_glob_conn_filtered(&rules_rt, conn, is_post);
}

BOOL connGroupsMaskBlocked(void *ctx, UINT32 groups_mask)
{
    return DriverCommon::confGroupsMaskBlocked(connFilterConf(ctx)->drvGroups, groups_mask);
}

BOOL connGroupsRulesConnFiltered(void *ctx, PFORT_CONF_META_CONN conn, UINT32 groups_mask)
{
    return DriverCommon::confGroupsRulesConnFiltered(*connFilterConf(ctx), conn, groups_mask);
}

BOOL connHostIpIncluded(
        void *ctx, PCFORT_CONF_META_CONN /*conn*/, PCFORT_CONF_RULE_FILTER_HOST host)
{
    const QVector<quint64> &nameIds = *static_cast<const QVector<quint64> *>(ctx);

    return std::any_of(nameIds.begin(), nameIds.end(),
            [&](quint64 nameId) { return fort_conf_host_name_included(host, nameId); });
}

inline constexpr FORT_CONF_CONN_FILTER_FUNCS connFilterFuncs = {
    .zones_ip_included = &connZonesIpIncluded,
    .zones_conn_filtered = &connZonesConnFiltered,
    .app_rule_conn_filtered = &connAppRuleConnFiltered,
    .rules_glob_conn_filtered = &connRulesGlobConnFiltered,
    .groups_mask_blocked = &connGroupsMaskBlocked,
    .groups_rules_conn_filtered = &connGroupsRulesConnFiltered,
};

FORT_CONF_META_CONN connFilterInput(PCFORT_CONF_META_CONN conn)
{
    return {
        .inbound = conn->inbound,
        .isIPv6 = conn->isIPv6,
        .flow_ip6 = conn->flow_ip6,
        .profile_id = conn->profile_id,
        .is_loopback = conn->is_loopback,
        .is_fort_service = conn->is_fort_service,
        .file_unknown = conn->file_unknown,
        .proxied = conn->proxied,
        .proxy_relay = conn->proxy_relay,
        .relay_unknown = conn->relay_unknown,
        .redirect_lost = conn->redirect_lost,
        .relay_reauth = conn->relay_reauth,
        .ip_proto = conn->ip_proto,
        .proxy_id = conn->proxy_id,
        .local_port = conn->local_port,
        .remote_port = conn->remote_port,
        .country = conn->country,
        .process_id = conn->process_id,
        .host_zones_mask = conn->host_zones_mask,
        .local_ip = conn->local_ip,
        .remote_ip = conn->remote_ip,
        .path = conn->path,
        .real_path = conn->real_path,
    };
}

DriverCommon::ConnFilterResult connFilterResult(PCFORT_CONF_META_CONN conn)
{
    if (conn->ignore)
        return DriverCommon::ConnFilterIgnored;

    if (conn->ask_to_connect)
        return DriverCommon::ConnFilterAsk;

    return conn->act.blocked ? DriverCommon::ConnFilterBlocked : DriverCommon::ConnFilterAllowed;
}

FORT_CONF_CONN_FILTER connFilter(const DriverCommon::ConnFilterConf &cf)
{
    PCFORT_CONF conf = &PCFORT_CONF_IO(cf.drvConfIo)->conf;

    return {
        .conf_flags = conf->flags,
        .conf = conf,
        .funcs = &connFilterFuncs,
        .ctx = const_cast<DriverCommon::ConnFilterConf *>(&cf),
    };
}

// The driver's path of the normalized path: points into its text
FORT_APP_PATH confAppPath(const QString &normPath)
{
    return {
        .len = quint16(normPath.size() * sizeof(WCHAR)),
        .buffer = normPath.utf16(),
    };
}

// The LAN connection allowed by the flags, as the driver checks its App's proxy
void connLanProxied(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData)
{
    if (!fort_conf_conn_lan_file_waited(filter, conn, appData)) {
        fort_conf_conn_proxy_blocked(filter, conn, appData);
        return;
    }

    // Waits for the process's file, which may change its proxy or lets it take the connection
    conn->act.blocked = true;
    conn->reason = FORT_CONN_REASON_PUBLISHER_PENDING;
}

// The connection blocked by its Program's check, as the driver decides it
void connAppAllowed(
        PCFORT_CONF_CONN_FILTER filter, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData)
{
    fort_conf_conn_app_allowed(filter, conn, appData);

    // Allowed by the flags or decided by the known file
    if (!conn->act.blocked || !conn->file_unknown)
        return;

    if (fort_conf_conn_redirect_lost_blocked(filter, conn, appData))
        return;

    // The asked one is pended at once, else it waits silently for the process's file check
    if (!conn->ask_to_connect) {
        conn->reason = FORT_CONN_REASON_PUBLISHER_PENDING;
    }
}

}

namespace DriverCommon {

QString deviceName()
{
    return QLatin1String(FORT_DEVICE_NAME);
}

quint32 ioctlValidate()
{
    return FORT_IOCTL_VALIDATE;
}

quint32 ioctlSetServices()
{
    return FORT_IOCTL_SETSERVICES;
}

quint32 ioctlSetConf()
{
    return FORT_IOCTL_SETCONF;
}

quint32 ioctlSetFlags()
{
    return FORT_IOCTL_SETFLAGS;
}

quint32 ioctlGetLog()
{
    return FORT_IOCTL_GETLOG;
}

quint32 ioctlAddApp()
{
    return FORT_IOCTL_ADDAPP;
}

quint32 ioctlDelApp()
{
    return FORT_IOCTL_DELAPP;
}

quint32 ioctlSetZones()
{
    return FORT_IOCTL_SETZONES;
}

quint32 ioctlSetZoneFlag()
{
    return FORT_IOCTL_SETZONEFLAG;
}

quint32 ioctlAddHostIps()
{
    return FORT_IOCTL_ADDHOSTIPS;
}

quint32 ioctlSetCountries()
{
    return FORT_IOCTL_SETCOUNTRIES;
}

quint32 ioctlSetRules()
{
    return FORT_IOCTL_SETRULES;
}

quint32 ioctlSetRuleFlag()
{
    return FORT_IOCTL_SETRULEFLAG;
}

quint32 ioctlSetGroups()
{
    return FORT_IOCTL_SETGROUPS;
}

quint32 ioctlSetGroupFlags()
{
    return FORT_IOCTL_SETGROUPFLAGS;
}

quint32 ioctlSetSpeedLimits()
{
    return FORT_IOCTL_SETSPEEDLIMITS;
}

quint32 ioctlSetSpeedLimitFlags()
{
    return FORT_IOCTL_SETSPEEDLIMITFLAGS;
}

quint32 ioctlGetSpeedLimitStatus()
{
    return FORT_IOCTL_GETSPEEDLIMITSTATUS;
}

quint32 ioctlSetPeriods()
{
    return FORT_IOCTL_SETPERIODS;
}

quint32 ioctlBlockPending()
{
    return FORT_IOCTL_BLOCKPENDING;
}

quint32 ioctlTimeoutPending()
{
    return FORT_IOCTL_TIMEOUTPENDING;
}

quint32 ioctlReauthPending()
{
    return FORT_IOCTL_REAUTHPENDING;
}

quint32 ioctlAllowPending()
{
    return FORT_IOCTL_ALLOWPENDING;
}

quint32 ioctlAllowProc()
{
    return FORT_IOCTL_ALLOWPROC;
}

quint32 ioctlGetProcProxy()
{
    return FORT_IOCTL_GETPROCPROXY;
}

quint32 ioctlSetProcPublisher()
{
    return FORT_IOCTL_SETPROCPUBLISHER;
}

quint32 userErrorCode()
{
    return FORT_ERROR_USER_ERROR;
}

quint32 driverBlockedErrorCode()
{
    return ERROR_DRIVER_BLOCKED;
}

quint32 driverVersionErrorCode()
{
    return ERROR_REVISION_MISMATCH;
}

quint32 driverNotInstalledErrorCode()
{
    return ERROR_SERVICE_DOES_NOT_EXIST;
}

quint32 serviceStoppedErrorCode()
{
    return ERROR_SERVICE_NOT_ACTIVE;
}

qint64 systemToUnixTime(qint64 systemTime)
{
    return fort_system_to_unix_time(systemTime);
}

int bufferSize()
{
    return FORT_BUFFER_SIZE;
}

int speedLimitsStatusSize()
{
    return sizeof(FORT_SPEED_LIMITS_STATUS);
}

SpeedLimitStatus speedLimitStatus(const QByteArray &data, quint8 limitId)
{
    SpeedLimitStatus status;

    if (data.size() < speedLimitsStatusSize())
        return status;

    const int index = limitId - 1;
    if (index < 0 || index >= FORT_CONF_SPEED_LIMIT_MAX)
        return status;

    PCFORT_SPEED_LIMITS_STATUS limitsStatus = PCFORT_SPEED_LIMITS_STATUS(data.constData());
    if ((limitsStatus->mask & (1u << index)) == 0)
        return status;

    PCFORT_SPEED_LIMIT_STATUS limitStatus = &limitsStatus->limits[index];

    status.isValid = true;
    status.queuedBytes = limitStatus->queued_bytes;
    status.droppedCount = limitStatus->dropped_count;
    status.lostCount = limitStatus->lost_count;

    return status;
}

quint8 procProxyId(const QByteArray &data)
{
    if (data.size() < qsizetype(sizeof(FORT_PROC_PROXY)))
        return 0;

    PCFORT_PROC_PROXY procProxy = PCFORT_PROC_PROXY(data.constData());

    return procProxy->proxy_id;
}

quint32 confIoConfOff()
{
    return FORT_CONF_IO_CONF_OFF;
}

quint32 logAppHeaderSize()
{
    return FORT_LOG_APP_HEADER_SIZE;
}

quint32 logAppSize(quint16 pathLen)
{
    return FORT_LOG_APP_SIZE(pathLen);
}

quint32 logConnHeaderSize(bool isIPv6)
{
    return FORT_LOG_CONN_HEADER_SIZE(isIPv6);
}

quint32 logConnInheritPathOffset(quint16 pathLen, bool isIPv6)
{
    return FORT_LOG_CONN_INHERIT_PATH_OFFSET(pathLen, isIPv6);
}

quint32 logConnSize(quint16 pathLen, quint16 inheritPathLen, bool isIPv6)
{
    return FORT_LOG_CONN_SIZE(pathLen, inheritPathLen, isIPv6);
}

quint32 logProcStartHeaderSize()
{
    return FORT_LOG_PROC_START_HEADER_SIZE;
}

quint32 logProcStartSize(quint16 pathLen)
{
    return FORT_LOG_PROC_START_SIZE(pathLen);
}

quint32 logProcSignHeaderSize()
{
    return FORT_LOG_PROC_SIGN_HEADER_SIZE;
}

quint32 logProcSignSize(quint16 pathLen)
{
    return FORT_LOG_PROC_SIGN_SIZE(pathLen);
}

quint32 logProcNewHeaderSize()
{
    return FORT_LOG_PROC_NEW_HEADER_SIZE;
}

quint32 logProcNewInheritPathOffset(quint16 pathLen)
{
    return FORT_LOG_PROC_NEW_INHERIT_PATH_OFFSET(pathLen);
}

quint32 logProcNewSize(quint16 pathLen, quint16 inheritPathLen)
{
    return FORT_LOG_PROC_NEW_SIZE(pathLen, inheritPathLen);
}

quint32 logStatHeaderSize()
{
    return FORT_LOG_STAT_HEADER_SIZE;
}

quint32 logStatTrafSize(quint16 procCount)
{
    return FORT_LOG_STAT_TRAF_SIZE(procCount);
}

quint32 logStatSize(quint16 procCount)
{
    return FORT_LOG_STAT_SIZE(procCount);
}

quint32 logTimeSize()
{
    return FORT_LOG_TIME_SIZE;
}

quint32 logProcPidSize()
{
    return FORT_LOG_PROC_PID_SIZE;
}

quint32 logFlowStatSize()
{
    return FORT_LOG_FLOW_STAT_SIZE;
}

quint32 logFlowTrafHeaderSize()
{
    return FORT_LOG_FLOW_TRAF_HEADER_SIZE;
}

quint32 logFlowTrafSize(quint16 flowCount)
{
    return FORT_LOG_FLOW_TRAF_SIZE(flowCount);
}

quint32 logFlowClosedSize()
{
    return FORT_LOG_FLOW_CLOSED_SIZE;
}

quint32 logPendingDecidedSize()
{
    return FORT_LOG_PENDING_DECIDED_SIZE;
}

quint8 logType(const char *input)
{
    return fort_log_type(input);
}

void logAppHeaderWrite(char *output, const LogAppHeader &header)
{
    FORT_APP_FLAGS appFlags = {};
    appFlags.blocked = header.blocked;
    appFlags.alerted = header.alerted;

    fort_log_app_header_write(output, appFlags, header.pid, header.pathLen);
}

LogAppHeader logAppHeaderRead(const char *input)
{
    LogAppHeader header;
    FORT_APP_FLAGS appFlags = {};

    fort_log_app_header_read(input, &appFlags, &header.pid, &header.pathLen);

    header.blocked = appFlags.blocked;
    header.alerted = appFlags.alerted;

    return header;
}

void logConnHeaderWrite(
        char *output, PCFORT_CONF_META_CONN conn, quint16 pathLen, quint16 inheritPathLen)
{
    fort_log_conn_header_write(output, conn, pathLen, inheritPathLen);
}

void logConnHeaderRead(
        const char *input, PFORT_CONF_META_CONN conn, quint16 *pathLen, quint16 *inheritPathLen)
{
    fort_log_conn_header_read(input, conn, pathLen, inheritPathLen);
}

void logProcStartHeaderWrite(char *output, const FORT_LOG_PROC_START_HEADER &header)
{
    fort_log_proc_start_header_write(output, &header);
}

FORT_LOG_PROC_START_HEADER logProcStartHeaderRead(const char *input)
{
    FORT_LOG_PROC_START_HEADER header;

    fort_log_proc_start_header_read(input, &header);

    return header;
}

void logProcSignHeaderWrite(char *output, const FORT_LOG_PROC_SIGN_HEADER &header)
{
    fort_log_proc_sign_header_write(output, &header);
}

FORT_LOG_PROC_SIGN_HEADER logProcSignHeaderRead(const char *input)
{
    FORT_LOG_PROC_SIGN_HEADER header;

    fort_log_proc_sign_header_read(input, &header);

    return header;
}

void logProcNewHeaderWrite(char *output, const FORT_LOG_PROC_NEW_HEADER &header)
{
    fort_log_proc_new_header_write(output, &header);
}

FORT_LOG_PROC_NEW_HEADER logProcNewHeaderRead(const char *input)
{
    FORT_LOG_PROC_NEW_HEADER header;

    fort_log_proc_new_header_read(input, &header);

    return header;
}

quint16 logStatTrafHeaderRead(const char *input)
{
    quint16 procCount;

    fort_log_stat_traf_header_read(input, &procCount);

    return procCount;
}

void logTimeWrite(char *output, qint64 unixTime, int systemTimeChanged)
{
    fort_log_time_write(output, unixTime, systemTimeChanged);
}

void logTimeRead(const char *input, qint64 *unixTime, int *systemTimeChanged)
{
    fort_log_time_read(input, unixTime, systemTimeChanged);
}

void logProcPidWrite(char *output, FortLogType type, quint32 pid)
{
    fort_log_proc_pid_write(output, type, pid);
}

void logProcPidRead(const char *input, quint32 *pid)
{
    fort_log_proc_pid_read(input, pid);
}

void logFlowTrafHeaderWrite(char *output, quint16 flowCount)
{
    fort_log_flow_traf_header_write(output, flowCount);
}

quint16 logFlowTrafHeaderRead(const char *input)
{
    quint16 flowCount;

    fort_log_flow_traf_header_read(input, &flowCount);

    return flowCount;
}

char *logFlowStatWrite(char *output, const FORT_FLOW_STAT &flowStat)
{
    return fort_log_flow_stat_write(output, &flowStat);
}

FORT_FLOW_STAT logFlowStatRead(const char *input)
{
    FORT_FLOW_STAT flowStat;
    fort_log_flow_stat_read(input, &flowStat);
    return flowStat;
}

void logFlowClosedWrite(char *output, const FORT_FLOW_STAT &flowStat)
{
    fort_log_flow_closed_write(output, &flowStat);
}

FORT_FLOW_STAT logFlowClosedRead(const char *input)
{
    FORT_FLOW_STAT flowStat;
    fort_log_flow_closed_read(input, &flowStat);
    return flowStat;
}

void logPendingDecidedWrite(char *output, quint64 flowId)
{
    fort_log_pending_decided_write(output, flowId);
}

quint64 logPendingDecidedRead(const char *input)
{
    UINT64 flowId;
    fort_log_pending_decided_read(input, &flowId);
    return flowId;
}

bool confIp4InRange(const void *drvConf, quint32 ip, bool included, int addrGroupIndex)
{
    PCFORT_CONF_ADDR_LIST addr_list = confAddrList(drvConf, included, addrGroupIndex);
    if (addr_list == nullptr)
        return false;

    const ip_addr_t ip_addr = { .v4 = ip };

    return fort_conf_ip_inlist(addr_list, ip_addr, /*isIPv6=*/false);
}

bool confIp6InRange(const void *drvConf, const ip6_addr_t ip, bool included, int addrGroupIndex)
{
    PCFORT_CONF_ADDR_LIST addr_list = confAddrList(drvConf, included, addrGroupIndex);
    if (addr_list == nullptr)
        return false;

    const ip_addr_t ip_addr = { .v6 = ip };

    return fort_conf_ip_inlist(addr_list, ip_addr, /*isIPv6=*/true);
}

FORT_CONF_APP_FIND_RESULT confAppFind(const void *drvConf, const FORT_APP_PATH &path)
{
    PCFORT_CONF conf = PCFORT_CONF(drvConf);

    return fort_conf_app_find(conf, &path, fort_conf_app_exe_find, /*exe_context=*/nullptr);
}

FORT_CONF_APP_FIND_RESULT confAppFind(const void *drvConf, const QString &appPath)
{
    const QString normPath = FileUtil::normalizePath(appPath);

    return confAppFind(drvConf, confAppPath(normPath));
}

bool confAppFileNeeded(const void *drvConf, FORT_APP_DATA &appData, bool inherited)
{
    return fort_conf_app_file_needed(PCFORT_CONF(drvConf), &appData, inherited);
}

FORT_CONF_APP_FIND_RESULT confAppFileFind(const void *drvConf, const QString &appPath,
        const FORT_CONF_APP_FIND_RESULT &app, const FORT_APP_FILE &file)
{
    const QString normPath = FileUtil::normalizePath(appPath);
    const FORT_APP_PATH path = confAppPath(normPath);

    return fort_conf_app_file_find(PCFORT_CONF(drvConf), &path, app, file);
}

bool confAppFileMismatch(const FORT_APP_DATA &appData, const FORT_APP_FILE &file)
{
    FORT_APP_FLAGS mismatch = {};

    return fort_conf_app_file_mismatch(appData, file, &mismatch);
}

bool confAppPublisherProxyDiffers(const void *drvConf, const QString &appPath, bool direct)
{
    const QString normPath = FileUtil::normalizePath(appPath);
    const FORT_APP_PATH path = confAppPath(normPath);

    return fort_conf_app_publisher_proxy_differs(PCFORT_CONF(drvConf), &path, direct);
}

ConnPaths::ConnPaths(FORT_CONF_META_CONN &conn, const QString &appPath, const QString &procPath) :
    m_conn(conn),
    m_normAppPath(FileUtil::normalizePath(appPath)),
    m_normProcPath(FileUtil::normalizePath(procPath))
{
    m_conn.path = confAppPath(m_normAppPath);
    m_conn.real_path = confAppPath(m_normProcPath);
}

ConnPaths::~ConnPaths()
{
    m_conn.path = {}; // points into the m_normAppPath
    m_conn.real_path = {}; // points into the m_normProcPath
}

bool wildMatch(const QString &pattern, const QString &text)
{
    return wildmatch((const wm_char *) pattern.utf16(), (const wm_char *) text.utf16()) == WM_MATCH;
}

bool wildMatchPath(const QString &pattern, const QString &path)
{
    const auto normPattern = FileUtil::normalizePath(pattern);
    const auto normPath = FileUtil::normalizePath(path);

    return wildMatch(normPattern, normPath);
}

bool confRulesConnFiltered(
        const void *drvRules, PFORT_CONF_META_CONN conn, quint16 ruleId, const void *drvZones)
{
    if (drvRules == nullptr)
        return false;

    PCFORT_CONF_RULES rules = PCFORT_CONF_RULES(drvRules);
    PCFORT_CONF_ZONES zones = PCFORT_CONF_ZONES(drvZones);

    const FORT_CONF_RULES_RT rules_rt =
            fort_conf_rules_rt_make(rules, zones, /*active_periods_mask=*/0);

    return fort_conf_rules_rt_conn_filtered(&rules_rt, conn, ruleId);
}

bool confGroupsMaskBlocked(const void *drvGroups, quint32 groupsMask)
{
    if (drvGroups == nullptr)
        return false;

    PCFORT_CONF_GROUPS groups = static_cast<PCFORT_CONF_GROUPS>(drvGroups);

    return fort_conf_groups_mask_blocked(groups, groupsMask);
}

bool confGroupsRulesConnFiltered(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, quint32 groupsMask)
{
    PCFORT_CONF_GROUPS groups = static_cast<PCFORT_CONF_GROUPS>(cf.drvGroups);
    if (groups == nullptr || cf.drvRules == nullptr)
        return false;

    const FORT_CONF_RULES_RT rules_rt = connFilterRulesRt(cf);

    return fort_conf_groups_rules_conn_filtered(groups, &rules_rt, conn, groupsMask);
}

bool confRulesConnBlocked(const void *drvRules, PFORT_CONF_META_CONN conn, quint16 ruleId)
{
    conn->act.blocked = TRUE; /* default block */

    return confRulesConnFiltered(drvRules, conn, ruleId) && conn->act.blocked;
}

bool confConnRedirected(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData)
{
    const FORT_CONF_CONN_FILTER filter = connFilter(cf);

    if (!fort_conf_conn_proxy_redirectable(conn, filter.conf_flags))
        return false;

    return fort_conf_conn_proxy_relayed(&filter, conn)
            && fort_conf_conn_proxy_relay_port(&filter, conn, appData) != 0;
}

void confConnBind(const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData)
{
    const FORT_CONF_CONN_FILTER filter = connFilter(cf);

    fort_conf_conn_set_local_net(&filter, conn);

    ip_addr_t ip = {};
    if (fort_conf_conn_bind_ip(&filter, conn, appData, &ip)) {
        conn->local_ip = ip;
    }
}

bool proxyZonesNameSkipped(const FORT_CONF_PROXIES &proxies, quint8 proxyId, quint32 nameZonesMask)
{
    if (fort_conf_proxy_id_mask(proxyId) == 0)
        return false;

    const FORT_CONF_RULE_ZONES zones = proxies.zones[proxyId - 1];

    FORT_CONF_ZONES_CONN_FILTERED_OPT opt = { .rule_zones = zones };
    opt.accept.filtered = (zones.accept_mask != 0);
    opt.accept.included = (zones.accept_mask & nameZonesMask) != 0;
    opt.reject.included = (zones.reject_mask & nameZonesMask) != 0;

    return fort_conf_zones_conn_rejected(&opt);
}

ConnFilterResult confConnFilter(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_CONF_APP_FIND_RESULT &app)
{
    *conn = connFilterInput(conn); // reset the results

    conn->app = app;
    conn->host_ip_included = cf.hostNameIds ? &connHostIpIncluded : nullptr;
    conn->host_ip_ctx = const_cast<QVector<quint64> *>(cf.hostNameIds);

    const FORT_CONF_CONN_FILTER filter = connFilter(cf);

    PCFORT_CONF_PROXIES proxies = &filter.conf->proxies;

    if (fort_conf_conn_local_allowed(
                conn, filter.conf_flags, proxies->relay_ports, proxies->loopback_mask != 0))
        return ConnFilterAllowed;

    if (conn->loopback_app_decided && fort_conf_conn_loopback_unfiltered(&filter, conn, app.data))
        return ConnFilterAllowed;

    if (!fort_conf_conn_flags_filtered(&filter, conn)) {
        connAppAllowed(&filter, conn, app.data);
    } else if (fort_conf_conn_lan_proxied(&filter, conn)) {
        connLanProxied(&filter, conn, app.data);
    }

    fort_conf_conn_relay_kept(conn);

    return connFilterResult(conn);
}

bool confAppAsked(const FORT_CONF_FLAGS &confFlags, const FORT_APP_DATA &appData)
{
    return fort_conf_app_asked(confFlags, appData);
}

bool confIoValid(const void *drvConfIo, quint32 len)
{
    return fort_conf_io_valid(PCFORT_CONF_IO(drvConfIo), len);
}

bool confAppEntryValid(const void *drvAppEntry, quint32 len)
{
    return fort_conf_app_entry_valid(PCFORT_APP_ENTRY(drvAppEntry), len);
}

bool confZonesValid(const void *drvZones, quint32 len)
{
    return fort_conf_zones_valid(PCFORT_CONF_ZONES(drvZones), len);
}

bool confRulesValid(const void *drvRules, quint32 len)
{
    return fort_conf_rules_valid(PCFORT_CONF_RULES(drvRules), len);
}

bool provRegister(bool bootFilter)
{
    const FORT_PROV_INIT_CONF init_conf = {
        .sublayer_weight = FORT_SUBLAYER_MAX_WEIGHT,
    };

    fort_prov_init(init_conf);

    const FORT_PROV_BOOT_CONF boot_conf = {
        .boot_filter = bootFilter,
    };

    return fort_prov_trans_register(boot_conf) == 0;
}

void provUnregister()
{
    fort_prov_trans_unregister();
}

}
