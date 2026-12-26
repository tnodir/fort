#include "servicehandle.h"

#include <QDeadlineTimer>
#include <QThread>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include "service_types.h"
#include "servicemanageriface.h"

namespace {

inline constexpr int stopWaitTimeoutMsecs = 30000;
inline constexpr int stopWaitPollMsecs = 100;

inline constexpr int deleteWaitTimeoutMsecs = 10000;
inline constexpr int deleteWaitPollMsecs = 100;

// Zeroed on a failure
SERVICE_STATUS_PROCESS queryServiceStatus(SvcHandle serviceHandle)
{
    SERVICE_STATUS_PROCESS status;
    DWORD len = 0;
    if (!serviceHandle
            || !QueryServiceStatusEx(SC_HANDLE(serviceHandle), SC_STATUS_PROCESS_INFO,
                    LPBYTE(&status), sizeof(status), &len))
        return {};

    return status;
}

}

ServiceHandle::ServiceHandle(
        const wchar_t *serviceName, quint32 managerAccess, quint32 serviceAccess)
{
    openService(serviceName, managerAccess, serviceAccess);
}

ServiceHandle::~ServiceHandle()
{
    closeService();
}

bool ServiceHandle::queryIsRunning()
{
    return queryState() == SERVICE_RUNNING;
}

bool ServiceHandle::queryIsStopped()
{
    return queryState() == SERVICE_STOPPED;
}

quint32 ServiceHandle::queryProcessId()
{
    return queryServiceStatus(m_serviceHandle).dwProcessId;
}

bool ServiceHandle::startService()
{
    return StartServiceW(SC_HANDLE(m_serviceHandle), 0, nullptr);
}

bool ServiceHandle::ensureServiceStarted()
{
    return startService() || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING;
}

bool ServiceHandle::stopService(ServiceControlCode controlCode)
{
    SERVICE_STATUS status;
    return ControlService(SC_HANDLE(m_serviceHandle), controlCode, &status);
}

bool ServiceHandle::stopServiceWait(ServiceControlCode controlCode)
{
    const QDeadlineTimer deadline(stopWaitTimeoutMsecs);

    for (;;) {
        const quint32 state = queryState();
        if (state == SERVICE_STOPPED)
            return true;

        if (state == 0 || deadline.hasExpired())
            return false;

        // A pending service doesn't accept the control yet: repeat it
        if (state != SERVICE_STOP_PENDING) {
            stopService(controlCode);
        }

        QThread::msleep(stopWaitPollMsecs);
    }
}

bool ServiceHandle::changeServiceConfig(quint32 serviceType, const wchar_t *binaryPath)
{
    return ChangeServiceConfigW(SC_HANDLE(m_serviceHandle), serviceType, SERVICE_NO_CHANGE,
            SERVICE_NO_CHANGE, binaryPath, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
}

bool ServiceHandle::createService(const CreateServiceArg &csa)
{
    const QDeadlineTimer deadline(deleteWaitTimeoutMsecs);

    // A deleted service exists until all its handles are closed, by other programs too
    while (!tryCreateService(csa)) {
        if (GetLastError() != ERROR_SERVICE_MARKED_FOR_DELETE || deadline.hasExpired())
            return false;

        QThread::msleep(deleteWaitPollMsecs);
    }

    SERVICE_DESCRIPTION sd = { (LPWSTR) csa.serviceDescription };
    ChangeServiceConfig2(SC_HANDLE(m_serviceHandle), SERVICE_CONFIG_DESCRIPTION, &sd);

    return true;
}

bool ServiceHandle::deleteService()
{
    return DeleteService(SC_HANDLE(m_serviceHandle));
}

bool ServiceHandle::setupServiceRestartConfig()
{
    constexpr int actionsCount = 3;

    SC_ACTION actions[actionsCount];
    actions[0].Type = SC_ACTION_RESTART;
    actions[0].Delay = 150;
    actions[1].Type = SC_ACTION_NONE;
    actions[1].Delay = 0;
    actions[2].Type = SC_ACTION_NONE;
    actions[2].Delay = 0;

    SERVICE_FAILURE_ACTIONS sfa;
    sfa.dwResetPeriod = 0;
    sfa.lpCommand = nullptr;
    sfa.lpRebootMsg = nullptr;
    sfa.cActions = actionsCount;
    sfa.lpsaActions = actions;

    return ChangeServiceConfig2(SC_HANDLE(m_serviceHandle), SERVICE_CONFIG_FAILURE_ACTIONS, &sfa);
}

quint32 ServiceHandle::queryState()
{
    return queryServiceStatus(m_serviceHandle).dwCurrentState;
}

bool ServiceHandle::tryCreateService(const CreateServiceArg &csa)
{
    m_serviceHandle = CreateServiceW(SC_HANDLE(m_managerHandle), csa.serviceName,
            csa.serviceDisplay, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL, csa.command, csa.serviceGroup, nullptr, csa.dependencies, nullptr,
            nullptr);

    return isServiceOpened();
}

void ServiceHandle::openService(
        const wchar_t *serviceName, quint32 managerAccess, quint32 serviceAccess)
{
    m_managerHandle = OpenSCManagerW(nullptr, nullptr, managerAccess);
    if (!m_managerHandle)
        return;

    if (serviceAccess != 0) {
        m_serviceHandle = OpenServiceW(SC_HANDLE(m_managerHandle), serviceName, serviceAccess);
    }
}

void ServiceHandle::closeService()
{
    if (m_serviceHandle) {
        CloseServiceHandle(SC_HANDLE(m_serviceHandle));
    }
    if (m_managerHandle) {
        CloseServiceHandle(SC_HANDLE(m_managerHandle));
    }
}
