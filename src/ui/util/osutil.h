#ifndef OSUTIL_H
#define OSUTIL_H

#include <QDateTime>
#include <QObject>
#include <QProcessEnvironment>

enum BeepType {
    BeepError = 0x10,
    BeepQuestion = 0x20,
    BeepWarning = 0x30,
    BeepInfo = 0x40,
    BeepSimple = -1
};

enum SoundType {
    SoundDefault = 0,
};

class OsUtil
{
public:
    static QString pidToPath(quint32 pid, bool isKernelPath = false);

    static bool openFolder(const QString &filePath);
    static bool openUrl(const QUrl &url);
    static bool openUrlOrFolder(const QString &path);

    static bool openIpLocationUrl(const QString &ip);
    // The file's report by its content's SHA-256
    static bool openVirusTotalUrl(const QByteArray &contentHash);

    static bool openUserGuide(const QString &section);

    static void *createMutex(const char *name, bool &isSingleInstance);
    static void closeMutex(void *mutexHandle);

    static quint32 lastErrorCode();
    static void setLastErrorCode(quint32 errorCode);
    static QString errorMessage(quint32 errorCode = lastErrorCode());

    static QString userName();
    static bool isUserAdmin();

    static bool isHvciRunning();

    static bool isSystemLightTheme();

    static QDateTime bootTime();

    static bool beep(BeepType type = BeepSimple);
    static bool playSound(SoundType type = SoundDefault);

    static bool setCurrentThreadName(const QString &name);
    static void setThreadIsBusy(bool on);

    static bool allowOtherForegroundWindows();
    static bool excludeWindowFromCapture(QWidget *window, bool on = true);

    static bool registerAppRestart();

    static void beginRestartClients();
    static void waitRestartClients();
    static void endRestartClients();
    static void restartClient();

    static void startService(const QString &serviceName);

    // The original arguments: QCoreApplication::arguments() lacks the ones processed by Qt
    static QStringList commandLineArguments(bool withProgramPath = false);

    static void restart();
    static void quit(const QString &reason);

    static bool runCommand(const QString &command, const QString &workingDir = {});
    static bool executeCommand(const QStringList &commandArgs,
            const QProcessEnvironment &env = QProcessEnvironment::systemEnvironment());
    static bool runAsAdmin(const QString &args);
};

#endif // OSUTIL_H
