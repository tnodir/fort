#include "serviceinfomanager.h"

#include <QLoggingCategory>
#include <QTimer>

#include <algorithm>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <util/fileutil.h>
#include <util/regkey.h>
#include <util/service/servicehandle.h>
#include <util/service/servicelistmonitor.h>
#include <util/service/servicemonitor.h>

namespace {

const QLoggingCategory LC("manager.serviceInfo");

const char *const servicesSubKey = R"(SYSTEM\CurrentControlSet\Services)";
const char *const serviceImagePathKey = "ImagePath";
const char *const serviceImagePathOldKey = "_Fort_ImagePath";
const char *const serviceTypeKey = "Type";
const char *const serviceHostSplitDisableKey = "SvcHostSplitDisable";
const char *const serviceDllKey = "ServiceDll";
const char *const serviceParametersKey = "Parameters";
const char *const serviceTypeOldKey = "_Fort_Type";
const char *const serviceTrackFlagsKey = "_FortTrackFlags";

// SERVICE_USER_SERVICE | SERVICE_USERSERVICE_INSTANCE
inline constexpr quint32 userServiceInstanceTypeMask = 0xC0;

inline constexpr int serviceRestartCheckInterval = 100; // msec
inline constexpr int serviceRestartCheckCount = 300; // 30 seconds

struct ServiceConfig
{
    bool expandImagePath = false;
    quint32 serviceType = 0;
    QString imagePath;
};

struct ServiceInfoListArgs
{
    bool displayName = true;
    QHash<quint32, int> processServicesCounts; // process id -> services count
    QVector<ServiceInfo> infoList;
};

QString getServiceDll(const RegKey &svcReg, bool *expand = nullptr)
{
    QVariant dllPathVar = svcReg.value(serviceDllKey, expand);
    if (dllPathVar.isNull()) {
        const RegKey paramsReg(svcReg, serviceParametersKey);
        dllPathVar = paramsReg.value(serviceDllKey, expand);
    }

    return dllPathVar.toString();
}

QString resolveSvcHostServiceName(const RegKey &servicesReg, const QString &serviceName)
{
    const RegKey svcReg(servicesReg, serviceName);

    const quint32 serviceType = svcReg.value(serviceTypeKey).toUInt();

    // Check a per-user service's instance
    if ((serviceType & userServiceInstanceTypeMask) == userServiceInstanceTypeMask) {
        const int pos = serviceName.lastIndexOf('_');
        if (pos > 0) {
            return serviceName.left(pos);
        }
    }

    return serviceName;
}

bool hasServiceDll(const RegKey &svcReg)
{
    if (!getServiceDll(svcReg).isEmpty())
        return true;

    // The non-elevated UI process may have no read access to the key (e.g. of "lmhosts")
    const RegKey paramsReg(svcReg, serviceParametersKey);

    return paramsReg.isAccessDenied();
}

bool checkIsSvcHostService(const RegKey &svcReg)
{
    const auto imagePath = svcReg.value(serviceImagePathKey).toString();
    if (!imagePath.contains(R"(\system32\svchost.exe)", Qt::CaseInsensitive))
        return false;

    return hasServiceDll(svcReg);
}

quint16 getServiceTrackFlags(const RegKey &svcReg)
{
    return svcReg.value(serviceTrackFlagsKey).toUInt();
}

QString getServiceImagePathSuffix(const QString &serviceName)
{
    return " -s " + serviceName;
}

// Other arguments may be added after ours
bool isServiceImagePathTracked(const QString &imagePath, const QString &serviceName)
{
    const QString arg = getServiceImagePathSuffix(serviceName);

    const int pos = imagePath.indexOf(arg, 0, Qt::CaseInsensitive);
    if (pos < 0)
        return false;

    const int endPos = pos + arg.size();

    return endPos == imagePath.size() || imagePath.at(endPos).isSpace();
}

bool isOwnProcessType(quint32 serviceType)
{
    return (serviceType & ServiceInfo::TypeWin32) == ServiceInfo::TypeWin32OwnProcess;
}

// The per-user service's own process instance doesn't start: keep its type,
// the unique image path runs it in a separate process anyway
quint32 getServiceTrackedType(quint32 serviceType)
{
    if ((serviceType & ServiceInfo::TypeUserService) != 0)
        return serviceType;

    return (serviceType & ~quint32(ServiceInfo::TypeWin32)) | ServiceInfo::TypeWin32OwnProcess;
}

bool isServiceTypeTracked(const RegKey &svcReg, quint32 serviceType)
{
    const quint32 origType = svcReg.value(serviceTypeOldKey).toUInt();

    return serviceType == getServiceTrackedType(origType);
}

ServiceConfig getServiceConfig(const RegKey &svcReg)
{
    ServiceConfig conf;
    conf.imagePath = svcReg.value(serviceImagePathKey, &conf.expandImagePath).toString();
    conf.serviceType = svcReg.value(serviceTypeKey).toUInt();

    return conf;
}

// Change the SCM's database too to apply the changes on the service's restart
void setServiceConfig(RegKey &svcReg, const QString &serviceName, const ServiceConfig &conf)
{
    ServiceHandle svc((LPCWSTR) serviceName.utf16(), SC_MANAGER_CONNECT, SERVICE_CHANGE_CONFIG);
    if (svc.changeServiceConfig(conf.serviceType, (LPCWSTR) conf.imagePath.utf16()))
        return;

    qCWarning(LC) << "Change service config error:" << serviceName << GetLastError();

    // The changes will be applied on the system's restart
    svcReg.setValue(serviceImagePathKey, conf.imagePath, conf.expandImagePath);
    svcReg.setValue(serviceTypeKey, conf.serviceType);
}

// Windows Update may restore the service's original registry values
bool checkIsServiceTrackReset(const RegKey &svcReg, const QString &serviceName, quint16 trackFlags)
{
    if (trackFlags == 0)
        return false;

    const ServiceConfig conf = getServiceConfig(svcReg);

    return !isServiceImagePathTracked(conf.imagePath, serviceName)
            || !isServiceTypeTracked(svcReg, conf.serviceType);
}

void trackServiceImagePath(RegKey &svcReg, const QString &serviceName, ServiceConfig &conf)
{
    if (isServiceImagePathTracked(conf.imagePath, serviceName))
        return;

    svcReg.setValue(serviceImagePathOldKey, conf.imagePath, conf.expandImagePath);
    conf.imagePath += getServiceImagePathSuffix(serviceName);
}

void trackServiceType(RegKey &svcReg, ServiceConfig &conf)
{
    // The own process type is set by us (or the per-user service's type was broken by us)
    // or it's the original one
    if (!isOwnProcessType(conf.serviceType) || !svcReg.contains(serviceTypeOldKey)) {
        svcReg.setValue(serviceTypeOldKey, conf.serviceType);
    }

    const quint32 origType = svcReg.value(serviceTypeOldKey).toUInt();

    conf.serviceType = getServiceTrackedType(origType);
}

// Revert only own changes: Windows Update may set the new original values
void revertServiceImagePath(RegKey &svcReg, const QString &serviceName, ServiceConfig &conf)
{
    bool expand = false;
    const QString imagePath = svcReg.value(serviceImagePathOldKey, &expand).toString();

    if (isServiceImagePathTracked(conf.imagePath, serviceName) && !imagePath.isEmpty()) {
        conf.imagePath = imagePath;
        conf.expandImagePath = expand;
    }

    svcReg.removeValue(serviceImagePathOldKey);
}

void revertServiceType(RegKey &svcReg, ServiceConfig &conf)
{
    const quint32 shareType = svcReg.value(serviceTypeOldKey).toUInt();

    if (isOwnProcessType(conf.serviceType) && shareType != 0) {
        conf.serviceType = shareType;
    }

    svcReg.removeValue(serviceTypeOldKey);
}

void fillServiceInfo(ServiceInfo &info, const RegKey &svcReg,
        const ENUM_SERVICE_STATUS_PROCESSW *service, bool displayName)
{
    const SERVICE_STATUS_PROCESS &status = service->ServiceStatusProcess;
    const quint16 trackFlags = getServiceTrackFlags(svcReg);

    info.hasProcess = (status.dwProcessId != 0);
    info.isHostSplitDisabled = svcReg.value(serviceHostSplitDisableKey).toInt() != 0;
    info.isTrackReset = checkIsServiceTrackReset(svcReg, info.serviceName, trackFlags);
    info.isStoppable = (status.dwControlsAccepted & SERVICE_ACCEPT_STOP) != 0;
    info.serviceType = ServiceInfo::Type(status.dwServiceType);
    info.trackFlags = trackFlags;
    info.processId = status.dwProcessId;

    if (displayName) {
        info.displayName = QString::fromUtf16((const char16_t *) service->lpDisplayName);
    }
}

void fillServiceInfoList(ServiceInfoListArgs &ila, const RegKey &servicesReg,
        const ENUM_SERVICE_STATUS_PROCESSW *service, DWORD serviceCount)
{
    for (; serviceCount > 0; --serviceCount, ++service) {
        const quint32 processId = service->ServiceStatusProcess.dwProcessId;

        // Count all services to check the shared processes
        if (processId != 0) {
            ++ila.processServicesCounts[processId];
        }

        const auto realServiceName = QString::fromUtf16((const char16_t *) service->lpServiceName);

        const auto serviceName = resolveSvcHostServiceName(servicesReg, realServiceName);
        const RegKey svcReg(servicesReg, serviceName);

        if (!checkIsSvcHostService(svcReg))
            continue;

        ServiceInfo info;
        info.serviceName = serviceName;
        info.realServiceName = realServiceName;

        fillServiceInfo(info, svcReg, service, ila.displayName);

        ila.infoList.append(info);
    }
}

bool checkIsServiceProcessShared(const ServiceInfoListArgs &ila, const ServiceInfo &info)
{
    if (!info.hasProcess)
        return false;

    return ila.processServicesCounts.value(info.processId) > 1;
}

void updateServiceInfoListProcesses(ServiceInfoListArgs &ila)
{
    for (ServiceInfo &info : ila.infoList) {
        info.isProcessShared = checkIsServiceProcessShared(ila, info);
    }
}

void fillProcessServiceNames(QHash<quint32, QStringList> &processServices,
        const ENUM_SERVICE_STATUS_PROCESSW *service, DWORD serviceCount)
{
    for (; serviceCount > 0; --serviceCount, ++service) {
        const quint32 processId = service->ServiceStatusProcess.dwProcessId;
        if (processId == 0)
            continue;

        processServices[processId].append(
                QString::fromUtf16((const char16_t *) service->lpServiceName));
    }
}

template<typename Func>
void enumServices(DWORD state, Func handleServices)
{
    const SC_HANDLE mngr =
            OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);
    if (!mngr)
        return;

    constexpr DWORD bufferMaxSize = 32 * 1024;
    ENUM_SERVICE_STATUS_PROCESSW buffer[bufferMaxSize / sizeof(ENUM_SERVICE_STATUS_PROCESSW)];
    DWORD bytesRemaining = 0;
    DWORD serviceCount = 0;
    DWORD resumePoint = 0;

    while (EnumServicesStatusExW(mngr, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, state, (LPBYTE) buffer,
                   sizeof(buffer), &bytesRemaining, &serviceCount, &resumePoint, nullptr)
            || GetLastError() == ERROR_MORE_DATA) {

        handleServices(&buffer[0], serviceCount);

        if (bytesRemaining == 0)
            break;
    }

    CloseServiceHandle(mngr);
}

void getServiceInfoList(DWORD state, ServiceInfoListArgs &ila)
{
    const RegKey servicesReg(RegKey::HKLM, servicesSubKey);

    enumServices(state, [&](const ENUM_SERVICE_STATUS_PROCESSW *service, DWORD serviceCount) {
        fillServiceInfoList(ila, servicesReg, service, serviceCount);
    });

    updateServiceInfoListProcesses(ila);
}

// Windows 10+ runs each service in its own process, unless the memory is low
bool isHostSplit(const QVector<ServiceInfo> &serviceInfoList)
{
    return std::any_of(
            serviceInfoList.cbegin(), serviceInfoList.cend(), [](const ServiceInfo &info) {
                return info.hasProcess && !info.isProcessShared && !info.isTracked()
                        && !info.isOwnProcess();
            });
}

bool isServiceToTrack(const ServiceInfo &info, bool hostSplit)
{
    if (info.isTracked() || info.isOwnProcess())
        return false;

    if (info.hasProcess) {
        return info.isProcessShared;
    }

    return !hostSplit || info.isHostSplitDisabled;
}

}

ServiceInfoManager::ServiceInfoManager(QObject *parent) : QObject(parent) { }

void ServiceInfoManager::setUp()
{
    setupServiceListMonitor();
}

QVector<ServiceInfo> ServiceInfoManager::loadServiceInfoList(
        ServiceInfo::State state, bool displayName)
{
    ServiceInfoListArgs ila = { .displayName = displayName };

    getServiceInfoList(state, ila);

    return ila.infoList;
}

QHash<quint32, QStringList> ServiceInfoManager::loadProcessServiceNames()
{
    QHash<quint32, QStringList> processServices;

    enumServices(SERVICE_ACTIVE, [&](const ENUM_SERVICE_STATUS_PROCESSW *service, DWORD count) {
        fillProcessServiceNames(processServices, service, count);
    });

    return processServices;
}

QVector<ServiceInfo> ServiceInfoManager::ownProcessServices(
        const QVector<ServiceInfo> &serviceInfoList, int &processCount)
{
    QVector<ServiceInfo> list;

    for (const ServiceInfo &info : serviceInfoList) {
        // The changed service type may be not applied to the running service yet
        if (!info.isOwnProcess() || info.isProcessShared)
            continue;

        if (info.hasProcess) {
            ++processCount;
        }

        list.append(info);
    }

    return list;
}

QVector<ServiceInfo> ServiceInfoManager::servicesToTrack(
        const QVector<ServiceInfo> &serviceInfoList)
{
    const bool hostSplit = isHostSplit(serviceInfoList);

    QVector<ServiceInfo> list;

    for (const ServiceInfo &info : serviceInfoList) {
        if (isServiceToTrack(info, hostSplit)) {
            list.append(info);
        }
    }

    return list;
}

QString ServiceInfoManager::getSvcHostServiceDll(const QString &serviceName)
{
    const RegKey servicesReg(RegKey::HKLM, servicesSubKey);
    const RegKey svcReg(servicesReg, serviceName);

    bool expand = false;
    const QString dllPath = getServiceDll(svcReg, &expand);

    return expand ? FileUtil::expandPath(dllPath) : dllPath;
}

void ServiceInfoManager::trackService(const QString &serviceName)
{
    const RegKey servicesReg(RegKey::HKLM, servicesSubKey);
    RegKey svcReg(servicesReg, serviceName, RegKey::DefaultReadWrite);

    ServiceConfig conf = getServiceConfig(svcReg);

    trackServiceImagePath(svcReg, serviceName, conf);
    trackServiceType(svcReg, conf);

    setServiceConfig(svcReg, serviceName, conf);

    svcReg.setValue(serviceTrackFlagsKey, ServiceInfo::TrackImagePath | ServiceInfo::TrackType);
}

void ServiceInfoManager::revertService(const QString &serviceName)
{
    const RegKey servicesReg(RegKey::HKLM, servicesSubKey);
    RegKey svcReg(servicesReg, serviceName, RegKey::DefaultReadWrite);

    ServiceConfig conf = getServiceConfig(svcReg);

    revertServiceImagePath(svcReg, serviceName, conf);
    revertServiceType(svcReg, conf);

    setServiceConfig(svcReg, serviceName, conf);

    svcReg.removeValue(serviceTrackFlagsKey);
}

bool ServiceInfoManager::restartService(const QString &serviceName)
{
    ServiceHandle svc(
            (LPCWSTR) serviceName.utf16(), SC_MANAGER_CONNECT, SERVICE_STOP | SERVICE_QUERY_STATUS);

    // The service may be still stopping: startStoppedService() waits for it
    if (!svc.stopService(ServiceControlStopStandard) && svc.queryIsRunning()) {
        qCWarning(LC) << "Stop service error:" << serviceName;
        return false;
    }

    startStoppedService(serviceName, serviceRestartCheckCount);

    return true;
}

void ServiceInfoManager::monitorServices(const QVector<ServiceInfo> &serviceInfoList)
{
    for (const ServiceInfo &serviceInfo : serviceInfoList) {
        setupServiceMonitor(serviceInfo.serviceName);
    }
}

void ServiceInfoManager::repairTrackedServices(const QVector<ServiceInfo> &serviceInfoList)
{
    for (const ServiceInfo &info : serviceInfoList) {
        if (!info.isTrackReset)
            continue;

        qCWarning(LC) << "Repair the reset trackable service:" << info.serviceName;

        trackService(info.serviceName);
    }
}

void ServiceInfoManager::startStoppedService(const QString &serviceName, int checkCount)
{
    ServiceHandle svc((LPCWSTR) serviceName.utf16(), SC_MANAGER_CONNECT,
            SERVICE_QUERY_STATUS | SERVICE_START);

    if (svc.queryIsStopped()) {
        if (!svc.startService()) {
            qCWarning(LC) << "Start service error:" << serviceName << GetLastError();
        }
        return;
    }

    if (--checkCount <= 0) {
        qCWarning(LC) << "Stop service timeout:" << serviceName;
        return;
    }

    QTimer::singleShot(serviceRestartCheckInterval, this,
            [=, this] { startStoppedService(serviceName, checkCount); });
}

void ServiceInfoManager::setupServiceListMonitor()
{
    m_serviceListMonitor = new ServiceListMonitor(this);

    connect(m_serviceListMonitor, &ServiceListMonitor::servicesCreated, this,
            &ServiceInfoManager::onServicesCreated);

    m_serviceListMonitor->startMonitor();
}

void ServiceInfoManager::setupServiceMonitor(const QString &serviceName)
{
    if (isServiceMonitoring(serviceName))
        return;

    auto serviceMonitor = new ServiceMonitor(serviceName, m_serviceListMonitor);

    connect(serviceMonitor, &ServiceMonitor::stateChanged, this,
            [=, this] { onServiceStateChanged(serviceMonitor); });

    startServiceMonitor(serviceMonitor);
}

bool ServiceInfoManager::isServiceMonitoring(const QString &serviceName) const
{
    return m_serviceMonitors.contains(serviceName);
}

void ServiceInfoManager::startServiceMonitor(ServiceMonitor *serviceMonitor)
{
    m_serviceMonitors.insert(serviceMonitor->serviceName(), serviceMonitor);

    serviceMonitor->startMonitor(m_serviceListMonitor->managerHandle());
}

void ServiceInfoManager::stopServiceMonitor(ServiceMonitor *serviceMonitor)
{
    m_serviceMonitors.remove(serviceMonitor->serviceName());

    delete serviceMonitor;
}

void ServiceInfoManager::onServicesCreated(const QStringList &serviceNames)
{
    const RegKey servicesReg(RegKey::HKLM, servicesSubKey);

    for (const QString &name : serviceNames) {
        const auto serviceName = resolveSvcHostServiceName(servicesReg, name);

        const RegKey svcReg(servicesReg, serviceName);

        if (!checkIsSvcHostService(svcReg))
            continue;

        setupServiceMonitor(serviceName);
    }
}

void ServiceInfoManager::onServiceStateChanged(ServiceMonitor *serviceMonitor)
{
    switch (serviceMonitor->state()) {
    case ServiceMonitor::ServiceStateUnknown: {
    } break;
    case ServiceMonitor::ServiceRunning: {
        onServiceStarted(serviceMonitor);
    } break;
    case ServiceMonitor::ServiceDeleting: {
        stopServiceMonitor(serviceMonitor);
    } break;
    }
}

void ServiceInfoManager::onServiceStarted(ServiceMonitor *serviceMonitor)
{
    constexpr int servicesCount = 1;

    QVector<ServiceInfo> services(servicesCount);

    ServiceInfo &info = services[0];
    info.hasProcess = true;
    info.processId = serviceMonitor->processId();
    info.serviceName = serviceMonitor->serviceName();

    emit servicesStarted(services, servicesCount);
}
