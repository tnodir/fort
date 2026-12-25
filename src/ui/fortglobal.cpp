#include "fortglobal.h"

#include <activity/activitymanager.h>
#include <appinfo/appfilemanager.h>
#include <appinfo/appinfocache.h>
#include <appinfo/appinfomanager.h>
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
#include <control/controlmanager.h>
#include <dns/dnsclientmanager.h>
#include <dns/dnsmanager.h>
#include <driver/drivermanager.h>
#include <fortmanager.h>
#include <fortsettings.h>
#include <hostinfo/hostinfocache.h>
#include <log/logmanager.h>
#include <manager/autoupdatemanager.h>
#include <manager/envmanager.h>
#include <manager/hotkeymanager.h>
#include <manager/nativeeventfilter.h>
#include <manager/serviceinfomanager.h>
#include <manager/servicemanager.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <model/bindlistmodel.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <model/scenariolistmodel.h>
#include <model/speedlimitlistmodel.h>
#include <model/timeperiodlistmodel.h>
#include <model/zonelistmodel.h>
#include <proxy/proxymanager.h>
#include <report/reportmanager.h>
#include <rpc/rpcmanager.h>
#include <stat/conntrafmanager.h>
#include <stat/pendingconnmanager.h>
#include <stat/quotamanager.h>
#include <stat/statconnmanager.h>
#include <stat/statmanager.h>
#include <task/taskmanager.h>
#include <theme/iconsettings.h>
#include <user/usersettings.h>
#include <util/net/myipfetcher.h>
#include <virustotal/virustotalmanager.h>

namespace Fort {

ActivityManager *activityManager()
{
    return IoC<ActivityManager>();
}

AppFileManager *appFileManager()
{
    return IoC<AppFileManager>();
}

AppInfoCache *appInfoCache()
{
    return IoC<AppInfoCache>();
}

AppInfoManager *appInfoManager()
{
    return IoC<AppInfoManager>();
}

AutoUpdateManager *autoUpdateManager()
{
    return IoC<AutoUpdateManager>();
}

ConfAppManager *confAppManager()
{
    return IoC<ConfAppManager>();
}

ConfGroupManager *confGroupManager()
{
    return IoC<ConfGroupManager>();
}

ConfManager *confManager()
{
    return IoC<ConfManager>();
}

ConfProxyManager *confProxyManager()
{
    return IoC<ConfProxyManager>();
}

ConfBindManager *confBindManager()
{
    return IoC<ConfBindManager>();
}

ConfPublisherManager *confPublisherManager()
{
    return IoC<ConfPublisherManager>();
}

ConfRuleManager *confRuleManager()
{
    return IoC<ConfRuleManager>();
}

ConfScenarioManager *confScenarioManager()
{
    return IoC<ConfScenarioManager>();
}

ConfSpeedLimitManager *confSpeedLimitManager()
{
    return IoC<ConfSpeedLimitManager>();
}

ConfTimePeriodManager *confTimePeriodManager()
{
    return IoC<ConfTimePeriodManager>();
}

ConfZoneManager *confZoneManager()
{
    return IoC<ConfZoneManager>();
}

ConnTrafManager *connTrafManager()
{
    return IoC<ConnTrafManager>();
}

ControlManager *controlManager()
{
    return IoC<ControlManager>();
}

DnsClientManager *dnsClientManager()
{
    return IoC<DnsClientManager>();
}

DnsManager *dnsManager()
{
    return IoC<DnsManager>();
}

DriverManager *driverManager()
{
    return IoC<DriverManager>();
}

EnvManager *envManager()
{
    return IoC<EnvManager>();
}

FirewallConf &conf()
{
    return confManager()->conf();
}

FortManager *fortManager()
{
    return IoC<FortManager>();
}

FortSettings *settings()
{
    return IoC<FortSettings>();
}

UserSettings *userSettings()
{
    return IoC<UserSettings>();
}

GroupListModel *groupListModel()
{
    return IoC<GroupListModel>();
}

HostInfoCache *hostInfoCache()
{
    return IoC<HostInfoCache>();
}

HotKeyManager *hotKeyManager()
{
    return IoC<HotKeyManager>();
}

IconSettings *iconSettings()
{
    return IoC<IconSettings>();
}

IniIcon &iniIcon()
{
    return iconSettings()->iniIcon();
}

IniOptions &ini()
{
    return settings()->iniOpt();
}

IniUser &iniUser()
{
    return userSettings()->iniUser();
}

LogManager *logManager()
{
    return IoC<LogManager>();
}

MyIpFetcher *myIpFetcher()
{
    return IoC<MyIpFetcher>();
}

NativeEventFilter *nativeEventFilter()
{
    return IoC<NativeEventFilter>();
}

PendingConnManager *pendingConnManager()
{
    return IoC<PendingConnManager>();
}

ProxyListModel *proxyListModel()
{
    return IoC<ProxyListModel>();
}

BindListModel *bindListModel()
{
    return IoC<BindListModel>();
}

ProxyManager *proxyManager()
{
    return IoC<ProxyManager>();
}

QuotaManager *quotaManager()
{
    return IoC<QuotaManager>();
}

ReportManager *reportManager()
{
    return IoC<ReportManager>();
}

RpcManager *rpcManager()
{
    return IoC<RpcManager>();
}

ScenarioListModel *scenarioListModel()
{
    return IoC<ScenarioListModel>();
}

ServiceInfoManager *serviceInfoManager()
{
    return IoC<ServiceInfoManager>();
}

ServiceManager *serviceManager()
{
    return IoC<ServiceManager>();
}

SpeedLimitListModel *speedLimitListModel()
{
    return IoC<SpeedLimitListModel>();
}

StatConnManager *statConnManager()
{
    return IoC<StatConnManager>();
}

StatManager *statManager()
{
    return IoC<StatManager>();
}

TaskManager *taskManager()
{
    return IoC<TaskManager>();
}

TimePeriodListModel *timePeriodListModel()
{
    return IoC<TimePeriodListModel>();
}

TranslationManager *translationManager()
{
    return IoC<TranslationManager>();
}

VirusTotalManager *virusTotalManager()
{
    return IoC<VirusTotalManager>();
}

WindowManager *windowManager()
{
    return IoC<WindowManager>();
}

ZoneListModel *zoneListModel()
{
    return IoC<ZoneListModel>();
}

} // namespace Fort
