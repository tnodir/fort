#include "controlcommandbackup.h"

#include <conf/confmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>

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

bool processCommandBackupAction(BackupAction backupAction, const QString &dirPath)
{
    switch (backupAction) {
    case BackupActionExport:
        return confManager()->exportBackup(dirPath);
    case BackupActionImport:
        return confManager()->importBackup(dirPath);
    default:
        return false;
    }
}

}

bool ControlCommandBackup::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    if (!checkArgs(args, r))
        return false;

    // The running instance has its own working directory
    args[1] = ControlCommandUtil::clientFilePath(args[1].toString());

    return true;
}

ControlCommandHelp ControlCommandBackup::help() const
{
    return {
        .summary = "Export or import the settings and the statistics",
        .usages = { "backup export|import <dir-path>" },
    };
}

bool ControlCommandBackup::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (backupActionByText(args.value(0).toString()) != BackupActionNone
            && !args.value(1).toString().isEmpty())
        return true;

    return setUsageResult(r);
}

bool ControlCommandBackup::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const BackupAction backupAction = backupActionByText(p.args.value(0).toString());

    const QString dirPath = p.args.value(1).toString();

    return ControlCommandUtil::checkActionResult(r,
            processCommandBackupAction(backupAction, dirPath),
            (backupAction == BackupActionExport) ? "Cannot export the backup"
                                                 : "Cannot import the backup");
}

int ControlCommandBackup::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return ControlWorker::backupWaitMsecs;
}
