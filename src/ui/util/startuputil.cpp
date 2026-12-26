#include "startuputil.h"

#include <QCoreApplication>
#include <QSettings>
#include <QThread>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <sqlite/dbvar.h>

#include <fort_version_l.h>

#include <util/fileutil.h>
#include <util/regkey.h>
#include <util/service/servicehandle.h>
#include <util/service/servicemanageriface.h>

namespace {

inline constexpr RegKey::Root regCurUserRoot = RegKey::HKCU;
const char *const regCurUserRun = R"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)";

inline constexpr RegKey::Root regAllUsersRoot = RegKey::HKLM;
const char *const regAllUsersRun = R"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)";

inline constexpr RegKey::Root regShellRoot = RegKey::HKCU;
const char *const regShellMenu = R"(SOFTWARE\Classes\SystemFileAssociations\.exe\Shell)";

inline constexpr RegKey::Root regSoundRoot = RegKey::HKCU;
const char *const regSoundApps = R"(AppEvents\Schemes\Apps)";

const wchar_t *const serviceNameStr = L"" APP_BASE_L L"Svc";
const wchar_t *const serviceDisplayStr = L"" APP_NAME_L L" Service";
const wchar_t *const serviceDescriptionStr = L"Manages " APP_NAME_L L" logic as background server";
const wchar_t *const serviceGroupStr = L"NetworkProvider"; // Group of "BFE" service
// Service Dependencies: Double null-terminated array of null-separated names of services
const wchar_t *const serviceDependenciesStr = L"BFE\0\0";

const wchar_t *const driverServiceNameStr = L"fortfw";
// The driver scripts' DISPNAME
const wchar_t *const driverServiceDisplayStr = L"" APP_NAME_L L" Driver";

QString startupShortcutPath()
{
    return FileUtil::applicationsLocation() + QLatin1Char('\\') + "Startup" + QLatin1Char('\\')
            + qApp->applicationName() + ".lnk";
}

QString nativeAppFilePath()
{
    return FileUtil::toNativeSeparators(FileUtil::nativeAppFilePath());
}

QString wrappedFilePath(const QString &filePath)
{
    return QString("\"%1\"").arg(filePath);
}

bool isAutorunForUser(RegKey::Root root, const char *key)
{
    const RegKey reg(root, key, RegKey::DefaultReadOnly);
    return reg.contains(APP_NAME);
}

bool isAutorunForCurrentUser()
{
    return isAutorunForUser(regCurUserRoot, regCurUserRun);
}

bool isAutorunForAllUsers()
{
    return isAutorunForUser(regAllUsersRoot, regAllUsersRun);
}

void setAutorunForUser(RegKey::Root root, const char *key, const QString &command)
{
    RegKey reg(root, key, RegKey::DefaultReadWrite);
    reg.setValue(APP_NAME, command);
}

void setAutorunForCurrentUser(const QString &command)
{
    setAutorunForUser(regCurUserRoot, regCurUserRun, command);
}

void setAutorunForAllUsers(const QString &command)
{
    setAutorunForUser(regAllUsersRoot, regAllUsersRun, command);
}

void removeAutorunForUser(RegKey::Root root, const char *key)
{
    RegKey reg(root, key, RegKey::DefaultReadWrite);
    reg.removeValue(APP_NAME);
}

void removeAutorunForCurrentUser()
{
    removeAutorunForUser(regCurUserRoot, regCurUserRun);
}

void removeAutorunForAllUsers()
{
    removeAutorunForUser(regAllUsersRoot, regAllUsersRun);
}

quint32 installServiceByArg(const CreateServiceArg &csa)
{
    ServiceHandle svc(csa.serviceName, SC_MANAGER_CREATE_SERVICE);
    if (!svc.isManagerOpened()) {
        return GetLastError();
    }

    if (!svc.createService(csa)) {
        const quint32 errorCode = GetLastError();
        return (errorCode == ERROR_SERVICE_EXISTS) ? 0 : errorCode;
    }

    svc.setupServiceRestartConfig();

    return 0;
}

bool uninstallServiceByName(const wchar_t *serviceName)
{
    ServiceHandle svc(serviceName, SC_MANAGER_ALL_ACCESS, SERVICE_ALL_ACCESS | DELETE);
    if (svc.isServiceOpened()) {
        svc.stopServiceWait();

        return svc.deleteService();
    }

    return false;
}

bool startServiceByName(const wchar_t *serviceName)
{
    ServiceHandle svc(serviceName, SC_MANAGER_CONNECT, SERVICE_START);
    if (svc.isServiceOpened()) {
        return svc.ensureServiceStarted();
    }

    return false;
}

bool stopServiceByName(const wchar_t *serviceName, ServiceControlCode controlCode)
{
    ServiceHandle svc(serviceName, SC_MANAGER_CONNECT,
            SERVICE_QUERY_STATUS | SERVICE_STOP | SERVICE_USER_DEFINED_CONTROL);
    if (svc.isServiceOpened()) {
        return svc.stopServiceWait(controlCode);
    }

    return false;
}

RegKey registryAppKey(quint32 flags = RegKey::DefaultReadOnly)
{
    const RegKey regSw(RegKey::HKLM, R"(SOFTWARE)", flags);

    return RegKey(regSw, APP_NAME, flags);
}

}

const wchar_t *StartupUtil::serviceName()
{
    return serviceNameStr;
}

const wchar_t *StartupUtil::serviceDisplayName()
{
    return serviceDisplayStr;
}

const wchar_t *StartupUtil::driverServiceName()
{
    return driverServiceNameStr;
}

const wchar_t *StartupUtil::driverServiceDisplayName()
{
    return driverServiceDisplayStr;
}

bool StartupUtil::isServiceInstalled()
{
    ServiceHandle svc(serviceNameStr, SC_MANAGER_CONNECT, SERVICE_INTERROGATE);

    return svc.isServiceOpened();
}

quint32 StartupUtil::installService()
{
    const QString command = wrappedFilePath(nativeAppFilePath()) + " --service";

    const CreateServiceArg csa = {
        .serviceName = serviceNameStr,
        .serviceDisplay = serviceDisplayStr,
        .serviceDescription = serviceDescriptionStr,
        .serviceGroup = serviceGroupStr,
        .dependencies = serviceDependenciesStr,
        .command = (LPCWSTR) command.utf16(),
    };

    const quint32 errorCode = installServiceByArg(csa);
    if (errorCode != 0)
        return errorCode;

    startService();

    QThread::msleep(100); // Let the service to start

    return 0;
}

void StartupUtil::uninstallService()
{
    uninstallServiceByName(serviceNameStr);
}

bool StartupUtil::isServiceRunning()
{
    ServiceHandle svc(serviceNameStr, SC_MANAGER_CONNECT, SERVICE_QUERY_STATUS);

    return svc.queryIsRunning();
}

quint32 StartupUtil::serviceProcessId()
{
    ServiceHandle svc(serviceNameStr, SC_MANAGER_CONNECT, SERVICE_QUERY_STATUS);

    return svc.queryProcessId();
}

bool StartupUtil::startService()
{
    return startServiceByName(serviceNameStr);
}

bool StartupUtil::stopService(ServiceControlCode controlCode)
{
    return stopServiceByName(serviceNameStr, controlCode);
}

bool StartupUtil::startDriverService()
{
    return startServiceByName(driverServiceNameStr);
}

bool StartupUtil::stopDriverService()
{
    return stopServiceByName(driverServiceNameStr, ServiceControlStopStandard);
}

StartupUtil::AutoRunMode StartupUtil::autoRunMode()
{
    return isAutorunForCurrentUser() ? StartupCurrentUser
                                     : (isAutorunForAllUsers() ? StartupAllUsers : StartupDisabled);
}

void StartupUtil::setAutoRunMode(int mode, const QString &defaultLanguage)
{
    // Remove link from Programs -> Startup
    // TODO: COMPAT: Remove after v4.1.0 (via v4.0.0)
    FileUtil::removeFile(startupShortcutPath());

    removeAutorunForCurrentUser();
    removeAutorunForAllUsers();

    if (mode == StartupDisabled)
        return;

    QStringList commandList = { wrappedFilePath(nativeAppFilePath()), "--launch" };

    if (!defaultLanguage.isEmpty()) {
        commandList << "--lang" << defaultLanguage;
    }

    const QString command = commandList.join(' ');

    switch (mode) {
    case StartupCurrentUser:
        setAutorunForCurrentUser(command);
        break;
    case StartupAllUsers:
        setAutorunForAllUsers(command);
        break;
    default:
        Q_UNREACHABLE();
    }
}

bool StartupUtil::isExplorerIntegrated()
{
    const RegKey regShell(regShellRoot, regShellMenu, RegKey::DefaultReadOnly);
    const RegKey reg(regShell, APP_NAME, RegKey::DefaultReadOnly);
    return !reg.isNull();
}

void StartupUtil::setExplorerIntegrated(bool integrate)
{
    RegKey regShell(regShellRoot, regShellMenu,
            integrate ? RegKey::DefaultCreate : RegKey::DefaultReadWrite);

    if (integrate) {
        const QString appFilePath = nativeAppFilePath();
        const QString wrappedPath = wrappedFilePath(appFilePath);

        RegKey reg(regShell, APP_NAME, RegKey::DefaultCreate);
        reg.setValue("Icon", appFilePath + QLatin1String(",0"));
        reg.setValue("MUIVerb", APP_NAME + QLatin1String(" ..."));

        RegKey regCommand(reg, "Command", RegKey::DefaultCreate);
        regCommand.setDefaultValue(wrappedPath + " -c prog add \"%1\"");
    } else {
        regShell.removeRecursively(APP_NAME);
    }
}

void StartupUtil::clearGlobalExplorerIntegrated()
{
    RegKey regShell(RegKey::HKLM, regShellMenu, RegKey::DefaultReadWrite);

    regShell.removeRecursively(APP_NAME);
}

bool StartupUtil::isSoundsPanelIntegrated()
{
    const RegKey regApps(regSoundRoot, regSoundApps, RegKey::DefaultReadOnly);
    const RegKey regApp(regApps, APP_BASE, RegKey::DefaultReadOnly);
    return !regApp.isNull();
}

void StartupUtil::setSoundsPanelIntegrated(bool integrate)
{
    RegKey regApps(regSoundRoot, regSoundApps,
            integrate ? RegKey::DefaultCreate : RegKey::DefaultReadWrite);

    if (integrate) {
        RegKey regApp(regApps, APP_BASE, RegKey::DefaultCreate);
        regApp.setDefaultValue(APP_NAME);

        RegKey regSound(regApp, "MessageNudge", RegKey::DefaultCreate);
        RegKey regSoundCur(regSound, ".Current", RegKey::DefaultCreate);
        regSoundCur.removeDefaultValue();
    } else {
        regApps.removeRecursively(APP_BASE);
    }
}

QString StartupUtil::registryPasswordHash()
{
    const RegKey regApp = registryAppKey();

    return regApp.value("passwordHash").toString();
}

void StartupUtil::setRegistryPasswordHash(const QString &passwordHash)
{
    RegKey regApp = registryAppKey(RegKey::DefaultCreate);

    regApp.setOrRemoveValue("passwordHash", DbVar::nullable(passwordHash));
}

void StartupUtil::setPortable(bool portable)
{
    const QString readmePortablePath = FileUtil::nativeAppBinLocation() + "/README.portable";

    if (portable) {
        FileUtil::copyFile(":/README.portable", readmePortablePath);
    } else {
        FileUtil::removeFile(readmePortablePath);
    }
}
