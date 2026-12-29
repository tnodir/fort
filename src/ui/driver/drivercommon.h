#ifndef DRIVERCOMMON_H
#define DRIVERCOMMON_H

#include <QObject>
#include <QVector>

#include <common/fortcmnutl.h>
#include <common/fortconf.h>
#include <common/fortlog.h>

#include <conf/speedlimit.h>

namespace DriverCommon {

enum ConnFilterResult : qint8 {
    ConnFilterAllowed = 0,
    ConnFilterBlocked,
    ConnFilterAsk, // Ask to Connect: the driver pends the connection
    ConnFilterIgnored, // Ignore: the other WFP filters decide
};

struct ConnFilterConf
{
    const void *drvConfIo = nullptr; // required
    const void *drvZones = nullptr;
    const void *drvRules = nullptr;
    const void *drvGroups = nullptr;

    // The ids of the host() filters' names whose addresses include the remote IP; null: no names'
    // addresses
    const QVector<quint64> *hostNameIds = nullptr;
};

struct LogAppHeader
{
    bool blocked = false;
    bool alerted = false;
    quint16 pathLen = 0;
    quint32 pid = 0;
};

QString deviceName();

quint32 ioctlValidate();
quint32 ioctlSetServices();
quint32 ioctlSetConf();
quint32 ioctlSetFlags();
quint32 ioctlGetLog();
quint32 ioctlAddApp();
quint32 ioctlDelApp();
quint32 ioctlSetZones();
quint32 ioctlSetZoneFlag();
quint32 ioctlAddHostIps();
quint32 ioctlSetCountries();
quint32 ioctlSetRules();
quint32 ioctlSetRuleFlag();
quint32 ioctlSetGroups();
quint32 ioctlSetGroupFlags();
quint32 ioctlSetSpeedLimits();
quint32 ioctlSetSpeedLimitFlags();
quint32 ioctlGetSpeedLimitStatus();
quint32 ioctlSetPeriods();
quint32 ioctlBlockPending();
quint32 ioctlTimeoutPending();
quint32 ioctlReauthPending();
quint32 ioctlAllowPending();
quint32 ioctlAllowProc();
quint32 ioctlGetProcProxy();
quint32 ioctlSetProcPublisher();

quint32 userErrorCode();
quint32 driverBlockedErrorCode();
quint32 driverVersionErrorCode();
quint32 driverNotInstalledErrorCode();
quint32 serviceStoppedErrorCode();

qint64 systemToUnixTime(qint64 systemTime);

int bufferSize();

int speedLimitsStatusSize();
SpeedLimitStatus speedLimitStatus(const QByteArray &data, quint8 limitId);

// The process's proxy read by the driver into ConfBuffer::writeProcProxy()'s data: 0 - direct
quint8 procProxyId(const QByteArray &data);

quint32 confIoConfOff();

quint32 logAppHeaderSize();
quint32 logAppSize(quint16 pathLen);

quint32 logConnHeaderSize(bool isIPv6 = false);
quint32 logConnInheritPathOffset(quint16 pathLen, bool isIPv6 = false);
quint32 logConnSize(quint16 pathLen, quint16 inheritPathLen, bool isIPv6 = false);

quint32 logProcStartHeaderSize();
quint32 logProcStartSize(quint16 pathLen);

quint32 logProcSignHeaderSize();
quint32 logProcSignSize(quint16 pathLen);

quint32 logProcNewHeaderSize();
quint32 logProcNewInheritPathOffset(quint16 pathLen);
quint32 logProcNewSize(quint16 pathLen, quint16 inheritPathLen);

quint32 logStatHeaderSize();
quint32 logStatTrafSize(quint16 procCount);
quint32 logStatSize(quint16 procCount);

quint32 logTimeSize();

quint32 logProcPidSize();

quint32 logFlowStatSize();
quint32 logFlowTrafHeaderSize();
quint32 logFlowTrafSize(quint16 flowCount);

quint32 logFlowClosedSize();

quint32 logPendingDecidedSize();

quint8 logType(const char *input);

void logAppHeaderWrite(char *output, const LogAppHeader &header);
LogAppHeader logAppHeaderRead(const char *input);

void logConnHeaderWrite(
        char *output, PCFORT_CONF_META_CONN conn, quint16 pathLen, quint16 inheritPathLen);
void logConnHeaderRead(
        const char *input, PFORT_CONF_META_CONN conn, quint16 *pathLen, quint16 *inheritPathLen);

void logProcStartHeaderWrite(char *output, const FORT_LOG_PROC_START_HEADER &header);
FORT_LOG_PROC_START_HEADER logProcStartHeaderRead(const char *input);

void logProcSignHeaderWrite(char *output, const FORT_LOG_PROC_SIGN_HEADER &header);
FORT_LOG_PROC_SIGN_HEADER logProcSignHeaderRead(const char *input);

void logProcNewHeaderWrite(char *output, const FORT_LOG_PROC_NEW_HEADER &header);
FORT_LOG_PROC_NEW_HEADER logProcNewHeaderRead(const char *input);

quint16 logStatTrafHeaderRead(const char *input);

void logTimeWrite(char *output, qint64 unixTime, int systemTimeChanged);
void logTimeRead(const char *input, qint64 *unixTime, int *systemTimeChanged);

void logProcPidWrite(char *output, FortLogType type, quint32 pid);
void logProcPidRead(const char *input, quint32 *pid);

void logFlowTrafHeaderWrite(char *output, quint16 flowCount);
quint16 logFlowTrafHeaderRead(const char *input);

char *logFlowStatWrite(char *output, const FORT_FLOW_STAT &flowStat);
FORT_FLOW_STAT logFlowStatRead(const char *input);

void logFlowClosedWrite(char *output, const FORT_FLOW_STAT &flowStat);
FORT_FLOW_STAT logFlowClosedRead(const char *input);

void logPendingDecidedWrite(char *output, quint64 flowId);
quint64 logPendingDecidedRead(const char *input);

bool confIp4InRange(const void *drvConf, quint32 ip, bool included = false, int addrGroupIndex = 0);
bool confIp6InRange(
        const void *drvConf, const ip6_addr_t ip, bool included = false, int addrGroupIndex = 0);

FORT_CONF_APP_FIND_RESULT confAppFind(const void *drvConf, const FORT_APP_PATH &path);

// The Program by the path only, then checked by the process's file, if it's needed
FORT_CONF_APP_FIND_RESULT confAppFind(const void *drvConf, const QString &appPath);
bool confAppFileNeeded(const void *drvConf, FORT_APP_DATA &appData, bool inherited = false);
FORT_CONF_APP_FIND_RESULT confAppFileFind(const void *drvConf, const QString &appPath,
        const FORT_CONF_APP_FIND_RESULT &app, const FORT_APP_FILE &file);
bool confAppFileMismatch(const FORT_APP_DATA &appData, const FORT_APP_FILE &file);
bool confAppPublisherProxyDiffers(const void *drvConf, const QString &appPath, bool direct = false);

// The connection's paths while it lives: of its App (inherited or the process's one) and of its
// process, matched by the path() filters; the conn's path and real_path point into its normalized
// texts
class ConnPaths
{
public:
    ConnPaths(FORT_CONF_META_CONN &conn, const QString &appPath, const QString &procPath);
    ~ConnPaths();

private:
    Q_DISABLE_COPY_MOVE(ConnPaths)

    FORT_CONF_META_CONN &m_conn;
    const QString m_normAppPath;
    const QString m_normProcPath;
};

bool wildMatch(const QString &pattern, const QString &text);
bool wildMatchPath(const QString &pattern, const QString &path);

bool confGroupsMaskBlocked(const void *drvGroups, quint32 groupsMask);
bool confGroupsRulesConnFiltered(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, quint32 groupsMask);

bool confRulesConnFiltered(const void *drvRules, PFORT_CONF_META_CONN conn, quint16 ruleId,
        const void *drvZones = nullptr);
bool confRulesConnBlocked(const void *drvRules, PFORT_CONF_META_CONN conn, quint16 ruleId);

// The App's connection is redirected to its proxy's relay by the driver: then the conn's proxied
bool confConnRedirected(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData);

// The App's connection is bound to its interface by the driver: sets the conn's local address
void confConnBind(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_APP_DATA &appData);

// The proxy's Zones skip the host name of the Hosts Zones' mask, as a connection to its address:
// only to the accepted ones, not to the rejected ones; the address Zones don't take a name
bool proxyZonesNameSkipped(const FORT_CONF_PROXIES &proxies, quint8 proxyId, quint32 nameZonesMask);

// The conn's input: direction, IP version, profile, loopback, protocol, addresses and ports; the
// remote IP's Hosts Zones
ConnFilterResult confConnFilter(
        const ConnFilterConf &cf, PFORT_CONF_META_CONN conn, const FORT_CONF_APP_FIND_RESULT &app);

// The App is asked as an unknown one by the "Ask to Connect" Filter Mode
bool confAppAsked(const FORT_CONF_FLAGS &confFlags, const FORT_APP_DATA &appData);

bool confIoValid(const void *drvConfIo, quint32 len);
bool confAppEntryValid(const void *drvAppEntry, quint32 len);
bool confZonesValid(const void *drvZones, quint32 len);
bool confRulesValid(const void *drvRules, quint32 len);

bool provRegister(bool bootFilter);
void provUnregister();

}

#endif // DRIVERCOMMON_H
