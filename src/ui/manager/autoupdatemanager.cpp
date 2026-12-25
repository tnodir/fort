#include "autoupdatemanager.h"

#include <QLoggingCategory>
#include <QProcess>
#include <QTimer>

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/servicemanager.h>
#include <rpc/rpcmanager.h>
#include <task/taskinfoupdatechecker.h>
#include <task/taskmanager.h>
#include <util/fileutil.h>
#include <util/net/netdownloader.h>
#include <util/osutil.h>
#include <util/stringutil.h>

using namespace Fort;

namespace {

const QLoggingCategory LC("manager.autoUpdate");

}

AutoUpdateManager::AutoUpdateManager(const QString &updatePath, QObject *parent) :
    TaskDownloader(parent), m_updatePath(updatePath + "update/")
{
    setDownloadMaxTryCount(3);
}

void AutoUpdateManager::setFlags(Flags v)
{
    if (m_flags != v) {
        m_flags = v;
        emit flagsChanged();
    }
}

void AutoUpdateManager::setFlag(Flag v, bool on)
{
    Flags flags = m_flags;
    flags.setFlag(v, on);
    setFlags(flags);
}

void AutoUpdateManager::setFileName(const QString &v)
{
    if (m_fileName != v) {
        m_fileName = v;
        emit fileNameChanged();
    }
}

void AutoUpdateManager::setErrorText(const QString &v)
{
    if (m_errorText != v) {
        m_errorText = v;
        emit errorTextChanged();
    }
}

int AutoUpdateManager::bytesReceived() const
{
    return downloader() ? downloader()->buffer().size() : m_installer.size;
}

void AutoUpdateManager::setUp()
{
    setupManager();
    setupRestart();
}

void AutoUpdateManager::tearDown()
{
    finish();
}

void AutoUpdateManager::setKeepCurrentVersion(bool v)
{
    if (m_keepCurrentVersion == v)
        return;

    m_keepCurrentVersion = v;

    emit keepCurrentVersionChanged();
}

void AutoUpdateManager::setupManager()
{
    setupConfManager();
    setupTaskManager();

    // Wait Installer's exit
    QTimer::singleShot(900, this, &AutoUpdateManager::clearUpdateDir);
}

void AutoUpdateManager::setupConfManager()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::iniChanged, this, &AutoUpdateManager::setupByConfIni);

    setupByConfIni();
}

void AutoUpdateManager::setupTaskManager()
{
    auto taskManager = Fort::taskManager();
    auto taskInfo = taskManager->taskInfoUpdateChecker();

    connect(this, &AutoUpdateManager::keepCurrentVersionChanged, taskManager,
            &TaskManager::appVersionUpdated);

    connect(taskManager, &TaskManager::appVersionUpdated, this,
            [=, this] { setupByTaskInfo(taskInfo); });

    setupByTaskInfo(taskInfo);
}

void AutoUpdateManager::setupRestart()
{
    if (settings()->isService()) {
        connect(serviceManager(), &ServiceManager::stopRestartingRequested, this,
                &AutoUpdateManager::onRestartClientsRequested);
    } else {
        if (!OsUtil::registerAppRestart()) {
            qCWarning(LC) << "Restart registration error";
        }
    }
}

bool AutoUpdateManager::startDownload()
{
    if (downloader())
        return false;

    run();

    return true;
}

bool AutoUpdateManager::setupDownloader()
{
    TaskDownloader::setupDownloader();

    downloader()->setUrl(m_installer.url);

    connect(downloader(), &NetDownloader::dataReceived, this,
            &AutoUpdateManager::bytesReceivedChanged);

    setErrorText({});

    setIsDownloaded(false);
    setIsDownloading(true);

    return true;
}

void AutoUpdateManager::downloadFinished(const QByteArray &data, bool success)
{
    if (success) {
        success = saveInstaller(data);

        setIsDownloaded(success);

        if (success && autoInstall()) {
            QMetaObject::invokeMethod(
                    this, [this] { runInstaller(/*silent=*/true); }, Qt::QueuedConnection);
        }
    } else {
        setErrorText("Download failed: " + downloader()->errorString());
    }

    setIsDownloading(false);

    finish(success);
}

void AutoUpdateManager::setupByTaskInfo(TaskInfoUpdateChecker *taskInfo)
{
    setIsNewVersion(taskInfo->isNewVersion());

    if (!hasUpdate())
        return;

    m_installer = taskInfo->installer();
    if (m_installer.url.isEmpty() || m_installer.size <= 0)
        return;

    setFileName(QUrl(m_installer.url).fileName());

    const bool downloaded = isInstallerSaved();

    qCDebug(LC) << "Check:" << fileName() << "downloaded:" << downloaded;

    if (downloaded) {
        setErrorText({});
    }

    setIsDownloaded(downloaded);

    const bool shouldDownload = (autoDownload() && isNewVersion());
    if (shouldDownload && !downloaded) {
        startDownload();
    }
}

void AutoUpdateManager::onRestartClientsRequested(bool restarting)
{
    if (restarting) {
        OsUtil::beginRestartClients();
    }

    emit restartClients(restarting);
}

void AutoUpdateManager::clearUpdateDir()
{
    if (isDownloaded() || isDownloading())
        return;

    if (!FileUtil::pathExists(updatePath()))
        return;

    if (FileUtil::removePath(updatePath())) {
        qCDebug(LC) << "Dir removed:" << updatePath();
    } else {
        qCWarning(LC) << "Dir remove error:" << updatePath();
    }
}

bool AutoUpdateManager::isInstallerSaved() const
{
    if (FileUtil::fileSize(installerPath()) != m_installer.size)
        return false;

    QString checksum;
    return FileUtil::fileChecksum(installerPath(), checksum) && checkInstallerChecksum(checksum);
}

bool AutoUpdateManager::saveInstaller(const QByteArray &fileData)
{
    if (fileData.size() != m_installer.size) {
        qCWarning(LC) << "Installer size mismatch error:" << fileData.size()
                      << "Expected:" << m_installer.size << fileName();

        setErrorText(QString("Installer size mismatch: %1, expected: %2")
                        .arg(QString::number(fileData.size()), QString::number(m_installer.size)));
        return false;
    }

    if (!checkInstallerChecksum(StringUtil::cryptoChecksum(fileData))) {
        setErrorText("Installer checksum mismatch");
        return false;
    }

    if (!FileUtil::writeFileData(installerPath(), fileData)) {
        qCWarning(LC) << "Installer save error:" << installerPath();

        setErrorText("Installer save error: " + FileUtil::toNativeSeparators(installerPath()));
        return false;
    }

    qCDebug(LC) << "Installer saved:" << installerPath();

    return true;
}

bool AutoUpdateManager::checkInstallerFile()
{
    QString checksum;
    if (!FileUtil::fileChecksum(installerPath(), checksum)) {
        qCWarning(LC) << "Installer open error:" << installerPath();

        setErrorText("Installer open error: " + FileUtil::toNativeSeparators(installerPath()));
        return false;
    }

    if (!checkInstallerChecksum(checksum)) {
        setErrorText("Installer checksum mismatch");
        return false;
    }

    return true;
}

bool AutoUpdateManager::checkInstallerChecksum(const QString &checksum) const
{
    if (checksum != m_installer.checksum) {
        qCWarning(LC) << "Installer checksum mismatch error:" << checksum
                      << "Expected:" << m_installer.checksum << fileName();
        return false;
    }

    return true;
}

void AutoUpdateManager::setupByConfIni()
{
    const auto &ini = Fort::ini();

    setKeepCurrentVersion(ini.updateKeepCurrentVersion());
    setAutoDownload(ini.updateAutoDownload());
    setAutoInstall(ini.updateAutoInstall());
}

bool AutoUpdateManager::runInstaller(bool silent)
{
    const QString installerPath = this->installerPath();

    if (!checkInstallerFile()) {
        setIsDownloaded(false);
        return false;
    }

    auto settings = Fort::settings();

    const QStringList args = installerArgs(settings, silent);

    if (!QProcess::startDetached(installerPath, args)) {
        qCWarning(LC) << "Run Installer error:" << installerPath << args;

        // The wizard's elevation may be cancelled by the user
        if (silent) {
            setErrorText("Installer start error: " + FileUtil::toNativeSeparators(installerPath));
        }
        return false;
    }

    qCDebug(LC) << "Run Installer:" << installerPath << args;

    if (silent) {
        quitBySilentInstaller(settings);
    } else if (!settings->hasService()) {
        // The Installer replaces the running executable
        OsUtil::quit("new version install");
    }

    return true;
}

void AutoUpdateManager::quitBySilentInstaller(FortSettings *settings)
{
    if (settings->isService()) {
        onRestartClientsRequested(/*restarting=*/true);
    }

    QTimer::singleShot(100, this, [&] { // Let clients to restart
        OsUtil::quit("new version install");
    });
}

QStringList AutoUpdateManager::installerArgs(FortSettings *settings, bool silent)
{
    QStringList args;

    if (silent) {
        args << "/VERYSILENT" << "/SUPPRESSMSGBOXES" << "/NOCANCEL";
    }

    // Log
    {
        const QString logPath = settings->logsPath() + "SetupLog.txt";

        args << QString("/LOG=%1").arg(logPath);
    }

    // Portable
    if (settings->isPortable()) {
        const QString appPath = FileUtil::toNativeSeparators(FileUtil::appBinLocation());

        args << QString("/PATH=%1").arg(appPath);

        // Portable Tasks
        args << installerPortableTasks(settings);
    }

    // Launch: the interactive Installer offers it itself
    if (silent && !settings->hasService()) {
        args << "/LAUNCH";
    }

    return args;
}

QString AutoUpdateManager::installerPortableTasks(FortSettings *settings)
{
    QString tasks = "/TASKS=portable";

    if (settings->hasService()) {
        tasks += ",service";
    }

    return tasks;
}

void AutoUpdateManager::onRestartClient(bool restarting)
{
    if (restarting) {
        OsUtil::restartClient();
    } else {
        OsUtil::quit("uninstall");
    }
}
