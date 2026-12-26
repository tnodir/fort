#ifndef SERVICEHANDLE_H
#define SERVICEHANDLE_H

#include <QObject>

#include "service_types.h"

using SvcHandle = void *;

struct CreateServiceArg
{
    const wchar_t *serviceName;
    const wchar_t *serviceDisplay;
    const wchar_t *serviceDescription;
    const wchar_t *serviceGroup;
    const wchar_t *dependencies;
    const wchar_t *command;
};

class ServiceHandle final
{
public:
    explicit ServiceHandle(
            const wchar_t *serviceName, quint32 managerAccess = 0, quint32 serviceAccess = 0);
    ~ServiceHandle();

    bool isManagerOpened() const { return m_managerHandle != 0; }
    bool isServiceOpened() const { return m_serviceHandle != 0; }

    bool queryIsRunning();
    bool queryIsStopped();
    // 0, if the service is stopped
    quint32 queryProcessId();

    bool startService();
    bool ensureServiceStarted();
    bool stopService(ServiceControlCode controlCode = ServiceControlStop);
    bool stopServiceWait(ServiceControlCode controlCode = ServiceControlStop);

    bool changeServiceConfig(quint32 serviceType, const wchar_t *binaryPath);

    bool createService(const CreateServiceArg &csa);
    bool deleteService();

    bool setupServiceRestartConfig();

private:
    quint32 queryState();

    bool tryCreateService(const CreateServiceArg &csa);

    void openService(const wchar_t *serviceName, quint32 managerAccess, quint32 serviceAccess);
    void closeService();

private:
    SvcHandle m_managerHandle = 0;
    SvcHandle m_serviceHandle = 0;
};

#endif // SERVICEHANDLE_H
