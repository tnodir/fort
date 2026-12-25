#ifndef FORTGLOBAL_H
#define FORTGLOBAL_H

#include <QObject>

#include <util/ioc/ioccontainer.h>

class ActivityManager;
class AppInfoCache;
class AppFileManager;
class AppInfoManager;
class AutoUpdateManager;
class ConfAppManager;
class ConfGroupManager;
class ConfManager;
class ConfProxyManager;
class ConfBindManager;
class ConfPublisherManager;
class ConfRuleManager;
class ConfScenarioManager;
class ConfSpeedLimitManager;
class ConfTimePeriodManager;
class ConfZoneManager;
class ConnTrafManager;
class ControlManager;
class DnsClientManager;
class DnsManager;
class DriverManager;
class EnvManager;
class FirewallConf;
class FortManager;
class FortSettings;
class GroupListModel;
class HostInfoCache;
class HotKeyManager;
class IconSettings;
class IniIcon;
class IniOptions;
class IniUser;
class LogManager;
class MyIpFetcher;
class NativeEventFilter;
class PendingConnManager;
class ProxyListModel;
class BindListModel;
class ProxyManager;
class QuotaManager;
class ReportManager;
class RpcManager;
class SpeedLimitListModel;
class ScenarioListModel;
class ServiceInfoManager;
class ServiceManager;
class StatConnManager;
class StatManager;
class TaskManager;
class TimePeriodListModel;
class TranslationManager;
class UserSettings;
class VirusTotalManager;
class WindowManager;
class ZoneListModel;

namespace Fort {

template<class T>
constexpr T *dependency()
{
    return IoCDependency<T>();
}

ActivityManager *activityManager();
AppFileManager *appFileManager();
AppInfoCache *appInfoCache();
AppInfoManager *appInfoManager();
AutoUpdateManager *autoUpdateManager();
ConfAppManager *confAppManager();
ConfGroupManager *confGroupManager();
ConfManager *confManager();
ConfProxyManager *confProxyManager();
ConfBindManager *confBindManager();
ConfPublisherManager *confPublisherManager();
ConfRuleManager *confRuleManager();
ConfScenarioManager *confScenarioManager();
ConfSpeedLimitManager *confSpeedLimitManager();
ConfTimePeriodManager *confTimePeriodManager();
ConfZoneManager *confZoneManager();
ConnTrafManager *connTrafManager();
ControlManager *controlManager();
DnsClientManager *dnsClientManager();
DnsManager *dnsManager();
DriverManager *driverManager();
EnvManager *envManager();
FirewallConf &conf();
FortManager *fortManager();
FortSettings *settings();
GroupListModel *groupListModel();
HostInfoCache *hostInfoCache();
HotKeyManager *hotKeyManager();
IconSettings *iconSettings();
IniIcon &iniIcon();
IniOptions &ini();
IniUser &iniUser();
LogManager *logManager();
MyIpFetcher *myIpFetcher();
NativeEventFilter *nativeEventFilter();
PendingConnManager *pendingConnManager();
ProxyListModel *proxyListModel();
BindListModel *bindListModel();
ProxyManager *proxyManager();
QuotaManager *quotaManager();
ReportManager *reportManager();
RpcManager *rpcManager();
ScenarioListModel *scenarioListModel();
ServiceInfoManager *serviceInfoManager();
ServiceManager *serviceManager();
SpeedLimitListModel *speedLimitListModel();
StatConnManager *statConnManager();
StatManager *statManager();
TaskManager *taskManager();
TimePeriodListModel *timePeriodListModel();
TranslationManager *translationManager();
UserSettings *userSettings();
VirusTotalManager *virusTotalManager();
WindowManager *windowManager();
ZoneListModel *zoneListModel();

}

#endif // FORTGLOBAL_H
