#include "osutil.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDesktopServices>
#include <QDir>
#include <QLoggingCategory>
#include <QOperatingSystemVersion>
#include <QProcess>
#include <QThread>
#include <QUrl>
#include <QWidget>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <lmcons.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <winternl.h>

#include <fort_version.h>

#include "fileutil.h"
#include "processinfo.h"
#include "regkey.h"

namespace {

const QLoggingCategory LC("util.osUtil");

// Longer than restart.bat's one, after which it launches the client anyway
inline constexpr qint64 instWaitTimeoutSecs = 10 * 60;
inline constexpr int instWaitPollMsecs = 100;

// Exists while the Installer runs
QString instTmpFilePath()
{
    return FileUtil::pathSlash(FileUtil::appBinLocation()) + "inst.tmp";
}

void setupCommandProcess(
        QProcess &process, const QStringList &commandArgs, const QString &workingDir = {})
{
    process.setProgram(qEnvironmentVariable("ComSpec", "cmd.exe"));
    process.setArguments(QStringList { "/c" } + commandArgs);
    process.setWorkingDirectory(workingDir);

    // Windows 7 gives the console process the GUI app's null standard handles, not the hidden
    // console's: its cmd.exe fails a script with them. Replace the output ones; the input stays
    // null (cf. "ping" instead of "timeout" in restart.bat)
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());

    qCDebug(LC) << "Run command:" << process.program() << process.arguments();
}

}

QString OsUtil::pidToPath(quint32 pid, bool isKernelPath)
{
    const ProcessInfo pi(pid);
    return pi.path(isKernelPath);
}

bool OsUtil::openFolder(const QString &filePath)
{
    const QString nativePath = QDir::toNativeSeparators(filePath);

    return QProcess::execute("explorer.exe", { "/select,", nativePath }) == 0;
}

bool OsUtil::openUrl(const QUrl &url)
{
    return QDesktopServices::openUrl(url);
}

bool OsUtil::openUrlOrFolder(const QString &path)
{
    const QUrl url = QUrl::fromUserInput(path);

    if (url.isLocalFile()) {
        const QFileInfo fi(path);
        if (!fi.isDir()) {
            return OsUtil::openFolder(path);
        }
        // else open the folder's content
    }

    return openUrl(url);
}

bool OsUtil::openIpLocationUrl(const QString &ip)
{
    return openUrl("https://www.iplocation.net/ip-lookup?query=" + ip);
}

bool OsUtil::openVirusTotalUrl(const QByteArray &contentHash)
{
    return openUrl(
            "https://www.virustotal.com/gui/file/" + QString::fromLatin1(contentHash.toHex()));
}

bool OsUtil::openUserGuide(const QString &section)
{
    return openUrl(APP_WIKI_URL "/Fort-Firewall-User-Guide#" + section);
}

void *OsUtil::createMutex(const char *name, bool &isSingleInstance)
{
    void *h = CreateMutexA(nullptr, FALSE, name);
    isSingleInstance = h && GetLastError() != ERROR_ALREADY_EXISTS;
    return h;
}

void OsUtil::closeMutex(void *mutexHandle)
{
    CloseHandle(mutexHandle);
}

quint32 OsUtil::lastErrorCode()
{
    return GetLastError();
}

void OsUtil::setLastErrorCode(quint32 errorCode)
{
    SetLastError(errorCode);
}

QString OsUtil::errorMessage(quint32 errorCode)
{
    LPWSTR buf = nullptr;

    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
                    | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, errorCode, 0, (LPWSTR) &buf, 0, nullptr);

    if (!buf) {
        return QString("System Error %1").arg(errorCode);
    }

    const QString text = QString::fromUtf16((const char16_t *) buf).trimmed();
    LocalFree(buf);
    return text;
}

QString OsUtil::userName()
{
    wchar_t buf[UNLEN + 1];
    DWORD len = UNLEN + 1;
    if (GetUserNameW(buf, &len)) {
        return QString::fromWCharArray(buf, int(len) - 1); // skip terminationg null char.
    }
    return QString();
}

bool OsUtil::isUserAdmin()
{
    SID_IDENTIFIER_AUTHORITY idAuth = SECURITY_NT_AUTHORITY;
    PSID adminGroup;
    BOOL res = AllocateAndInitializeSid(&idAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup);
    if (res) {
        if (!CheckTokenMembership(nullptr, adminGroup, &res)) {
            res = false;
        }
        FreeSid(adminGroup);
    }

    return res;
}

bool OsUtil::isHvciRunning()
{
    SYSTEM_CODEINTEGRITY_INFORMATION info = { .Length = sizeof(info) };

    const NTSTATUS status =
            NtQuerySystemInformation(SystemCodeIntegrityInformation, &info, sizeof(info), nullptr);
    if (!NT_SUCCESS(status))
        return false;

    return (info.CodeIntegrityOptions & CODEINTEGRITY_OPTION_HVCI_KMCI_ENABLED) != 0;
}

bool OsUtil::isSystemLightTheme()
{
    // The taskbar's theme: light before Windows 10
    if (QOperatingSystemVersion::current() < QOperatingSystemVersion::Windows10)
        return true;

    // No value before Windows 10 1903, when the taskbar is dark
    const RegKey regKey(
            RegKey::HKCU, R"(SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize)");

    return regKey.value("SystemUsesLightTheme").toInt() != 0;
}

QDateTime OsUtil::bootTime()
{
    return QDateTime::currentDateTime().addMSecs(-qint64(GetTickCount64()));
}

bool OsUtil::beep(BeepType type)
{
    return MessageBeep(type);
}

bool OsUtil::playSound(SoundType /*type*/)
{
    constexpr DWORD flags = SND_APPLICATION | SND_ALIAS | SND_ASYNC | SND_SENTRY;

    return PlaySoundA("MessageNudge", nullptr, flags);
}

bool OsUtil::setCurrentThreadName(const QString &name)
{
    if (name.isEmpty())
        return true;

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    const HRESULT hr = SetThreadDescription(GetCurrentThread(), (PCWSTR) name.utf16());
    return SUCCEEDED(hr);
#else
    return false;
#endif
}

void OsUtil::setThreadIsBusy(bool on)
{
    // Works correct only on Windows 11+
    SetThreadExecutionState(ES_CONTINUOUS | (on ? ES_SYSTEM_REQUIRED : 0));
}

bool OsUtil::allowOtherForegroundWindows()
{
    return AllowSetForegroundWindow(ASFW_ANY);
}

bool OsUtil::excludeWindowFromCapture(QWidget *window, bool on)
{
    const HWND hwnd = (HWND) window->winId();
    const DWORD affinity = on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;

    DWORD oldAffinity = 0;
    if (GetWindowDisplayAffinity(hwnd, &oldAffinity) && oldAffinity == affinity)
        return true;

    if (SetWindowDisplayAffinity(hwnd, affinity))
        return true;

    if (GetLastError() != ERROR_NOT_ENOUGH_MEMORY)
        return false;

    // Windows 10 can't change it for a window drawn by UpdateLayeredWindow(), but keeps the one
    // set before the layering
    const LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);

    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle & ~WS_EX_LAYERED);
    const bool ok = SetWindowDisplayAffinity(hwnd, affinity);
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);

    window->update(); // the layered window's contents are to be set anew

    return ok;
}

bool OsUtil::registerAppRestart()
{
    return SUCCEEDED(RegisterApplicationRestart(L"--launch", RESTART_NO_CRASH | RESTART_NO_REBOOT));
}

void OsUtil::beginRestartClients()
{
    FileUtil::writeFileData(instTmpFilePath(), {});

    // Create a restart script
    {
        const auto appPath = FileUtil::pathSlash(FileUtil::appBinLocation());
        const auto restartScriptPath = appPath + "restart.bat";

        FileUtil::removeFile(restartScriptPath);
        FileUtil::copyFile(":/scripts/restart.bat", restartScriptPath);
        QFile::setPermissions(restartScriptPath, QFile::WriteOwner);
    }
}

void OsUtil::waitRestartClients()
{
    const QString filePath = instTmpFilePath();

    // An interrupted installation leaves the file: count the timeout from its creation
    const qint64 fileSecs = QFileInfo(filePath).birthTime().secsTo(QDateTime::currentDateTime());
    const qint64 waitedSecs = qBound<qint64>(0, fileSecs, instWaitTimeoutSecs);

    const QDeadlineTimer deadline((instWaitTimeoutSecs - waitedSecs) * 1000);

    while (FileUtil::fileExists(filePath) && !deadline.hasExpired()) {
        // Qt's hidden windows get the broadcast messages
        QCoreApplication::processEvents();

        QThread::msleep(instWaitPollMsecs);
    }
}

void OsUtil::endRestartClients()
{
    FileUtil::removeFile(instTmpFilePath());
}

void OsUtil::restartClient()
{
    // Created by beginRestartClients()
    runCommand("restart.bat", /*workingDir=*/FileUtil::appBinLocation());

    quit("client required restart");
}

void OsUtil::startService(const QString &serviceName)
{
    const auto command = QString("ping -n 2 127.0.0.1 >NUL"
                                 " & sc start %1")
                                 .arg(serviceName);

    runCommand(command);
}

QStringList OsUtil::commandLineArguments(bool withProgramPath)
{
    QStringList list;

    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return list;

    for (int i = (withProgramPath ? 0 : 1); i < argc; ++i) {
        list.append(QString::fromWCharArray(argv[i]));
    }

    LocalFree(argv);

    return list;
}

void OsUtil::restart()
{
    const QString appFilePath = QCoreApplication::applicationFilePath();

    const QStringList args = commandLineArguments();

    qCDebug(LC) << "restart:" << appFilePath << args;

    qApp->connect(qApp, &QObject::destroyed, [=] { QProcess::startDetached(appFilePath, args); });

    quit("required restart");
}

void OsUtil::quit(const QString &reason)
{
    qCDebug(LC) << "Quit due" << reason;

    // Queued: it's ignored before QCoreApplication::exec(), e.g. the service's stop on its start
    QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
}

bool OsUtil::runCommand(const QString &command, const QString &workingDir)
{
    QProcess process;
    setupCommandProcess(process, { command }, workingDir);

    return process.startDetached();
}

bool OsUtil::executeCommand(const QStringList &commandArgs, const QProcessEnvironment &env)
{
    QProcess process;
    setupCommandProcess(process, commandArgs);
    process.setProcessEnvironment(env);

    process.start();

    if (!process.waitForFinished(-1))
        return false;

    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

bool OsUtil::runAsAdmin(const QString &args)
{
    const QString appFilePath = FileUtil::nativeAppFilePath();

    qCDebug(LC) << "Run as admin:" << appFilePath << args;

    SHELLEXECUTEINFOW sei = {
        .cbSize = sizeof(SHELLEXECUTEINFOW),
        .fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC,
        .lpVerb = L"runas",
        .lpFile = (LPCWSTR) appFilePath.utf16(),
        .lpParameters = (LPCWSTR) args.utf16(),
        .nShow = SW_HIDE,
    };

    if (!ShellExecuteExW(&sei) || !sei.hProcess)
        return false; // The UAC prompt may be cancelled

    WaitForSingleObject(sei.hProcess, INFINITE);

    DWORD exitCode = 1;
    GetExitCodeProcess(sei.hProcess, &exitCode);

    CloseHandle(sei.hProcess);

    return (exitCode == 0);
}
