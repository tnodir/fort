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
class ConfPublisherManager;
class ConfRuleManager;
class ConfSpeedLimitManager;
class ConfTimePeriodManager;
class ConfZoneManager;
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
class NativeEventFilter;
class PendingConnManager;
class ProxyListModel;
class ProxyManager;
class QuotaManager;
class ReportManager;
class RpcManager;
class SpeedLimitListModel;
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
ConfPublisherManager *confPublisherManager();
ConfRuleManager *confRuleManager();
ConfSpeedLimitManager *confSpeedLimitManager();
ConfTimePeriodManager *confTimePeriodManager();
ConfZoneManager *confZoneManager();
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
NativeEventFilter *nativeEventFilter();
PendingConnManager *pendingConnManager();
ProxyListModel *proxyListModel();
ProxyManager *proxyManager();
QuotaManager *quotaManager();
ReportManager *reportManager();
RpcManager *rpcManager();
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
