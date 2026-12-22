#include "controlcommandbackup.h"

#include <conf/confmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <stat/statmanager.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

enum BackupAction : quint32 {
    BackupActionNone = 0,
    BackupActionExport = (1 << 0),
    BackupActionImport = (1 << 1),
};

BackupAction backupActionByText(const QString &commandText)
{
    if (commandText == "export")
        return BackupActionExport;

    if (commandText == "import")
        return BackupActionImport;

    return BackupActionNone;
}

bool checkBackupUsage(const QVariantList &args, ProcessCommandResult &r)
{
    if (backupActionByText(args.value(0).toString()) != BackupActionNone
            && !args.value(1).toString().isEmpty())
        return true;

    r.errorMessage = "Usage: backup export|import <dir-path>";
    return false;
}

bool processCommandBackupAction(BackupAction backupAction, const QString &dirPath)
{
    auto statManager = Fort::statManager();
    auto confManager = Fort::confManager();

    switch (backupAction) {
    case BackupActionExport: {
        statManager->exportBackup(dirPath);

        return confManager->exportBackup(dirPath);
    }
    case BackupActionImport: {
        statManager->importBackup(dirPath);

        return confManager->importBackup(dirPath);
    }
    default:
        return false;
    }
}

}

bool ControlCommandBackup::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    if (!checkBackupUsage(args, r))
        return false;

    // The running instance has its own working directory
    args[1] = ControlCommandUtil::clientFilePath(args[1].toString());

    return true;
}

bool ControlCommandBackup::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    if (!checkBackupUsage(p.args, r))
        return false;

    const BackupAction backupAction = backupActionByText(p.args.value(0).toString());

    if (!ControlCommandUtil::checkCommandActionPassword(r, backupAction))
        return false;

    const QString dirPath = p.args.value(1).toString();

    if (!processCommandBackupAction(backupAction, dirPath)) {
        r.errorMessage = (backupAction == BackupActionExport) ? "Cannot export the backup"
                                                              : "Cannot import the backup";
        return false;
    }

    return true;
}

int ControlCommandBackup::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return ControlWorker::backupWaitMsecs;
}
