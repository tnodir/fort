#ifndef STARTUPUTIL_H
#define STARTUPUTIL_H

#include <QObject>

#include <util/service/service_types.h>

class StartupUtil
{
public:
    enum AutoRunMode : qint8 { StartupDisabled = 0, StartupCurrentUser, StartupAllUsers };

    static const wchar_t *serviceName();
    static const wchar_t *serviceDisplayName();
    static const wchar_t *driverServiceName();
    static const wchar_t *driverServiceDisplayName();

    static bool isServiceInstalled();
    static quint32 installService(); // Returns the Windows error code
    static void uninstallService();

    static bool isServiceRunning();
    // 0, if the service is stopped
    static quint32 serviceProcessId();

    static bool startService();
    static bool stopService(ServiceControlCode controlCode = ServiceControlStop);

    static bool startDriverService();
    static bool stopDriverService();

    static AutoRunMode autoRunMode();
    static void setAutoRunMode(int mode, const QString &defaultLanguage = QString());

    static bool isExplorerIntegrated();
    static void setExplorerIntegrated(bool integrate);

    static void clearGlobalExplorerIntegrated();

    static bool isSoundsPanelIntegrated();
    static void setSoundsPanelIntegrated(bool integrate);

    static QString registryPasswordHash();
    static void setRegistryPasswordHash(const QString &passwordHash);

    static void setPortable(bool portable);
};

#endif // STARTUPUTIL_H
