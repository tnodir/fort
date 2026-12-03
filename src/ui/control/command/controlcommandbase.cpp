#include "controlcommandbase.h"

#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

bool ControlCommandBase::processCommandClient(
        Control::Command command, QVariantList &args, ProcessCommandResult &r) const
{
    return prepareClientArgs(args, r)
            && Fort::controlManager()->postCommand(command, args, &r, resultWaitMsecs(args))
            && processClientResult(args, r);
}

bool ControlCommandBase::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    if (clientFileArg(args) != ClientFileRead)
        return true;

    return ControlCommandUtil::readClientFileArg(args, r);
}

bool ControlCommandBase::processClientResult(
        const QVariantList &args, ProcessCommandResult &r) const
{
    const ClientFileArg fileArg = clientFileArg(args);
    if (fileArg < ClientFileWrite)
        return true;

    return ControlCommandUtil::writeClientFileArg(
            args, r, /*isBase64Data=*/(fileArg == ClientFileWriteData));
}

int ControlCommandBase::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return ControlWorker::defaultWaitMsecs;
}
