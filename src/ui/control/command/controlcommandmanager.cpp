#include "controlcommandmanager.h"

#include <control/controlmanager.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>

#include "controlcommandaddr.h"
#include "controlcommandbackup.h"
#include "controlcommandblock.h"
#include "controlcommandconf.h"
#include "controlcommandconn.h"
#include "controlcommanddns.h"
#include "controlcommandfilter.h"
#include "controlcommandfiltermode.h"
#include "controlcommandgraph.h"
#include "controlcommandgroup.h"
#include "controlcommandhistory.h"
#include "controlcommandmain.h"
#include "controlcommandpending.h"
#include "controlcommandperiod.h"
#include "controlcommandprog.h"
#include "controlcommandproxy.h"
#include "controlcommandreport.h"
#include "controlcommandrpc.h"
#include "controlcommandrule.h"
#include "controlcommandscenario.h"
#include "controlcommandsimulate.h"
#include "controlcommandtraffic.h"
#include "controlcommandui.h"
#include "controlcommandutil.h"
#include "controlcommandwindow.h"
#include "controlcommandzone.h"

namespace {

inline constexpr ControlCommandMain commandMain;
inline constexpr ControlCommandGraph commandGraph;
inline constexpr ControlCommandFilter commandFilter;
inline constexpr ControlCommandFilterMode commandFilterMode;
inline constexpr ControlCommandBlock commandBlock;
inline constexpr ControlCommandProg commandProg;
inline constexpr ControlCommandGroup commandGroup;
inline constexpr ControlCommandConf commandConf;
inline constexpr ControlCommandBackup commandBackup;
inline constexpr ControlCommandZone commandZone;
inline constexpr ControlCommandRule commandRule;
inline constexpr ControlCommandAddr commandAddr;
inline constexpr ControlCommandDns commandDns;
inline constexpr ControlCommandPeriod commandPeriod;
inline constexpr ControlCommandProxy commandProxy;
inline constexpr ControlCommandScenario commandScenario;
inline constexpr ControlCommandSimulate commandSimulate;
inline constexpr ControlCommandConn commandConn;
inline constexpr ControlCommandTraffic commandTraffic;
inline constexpr ControlCommandHistory commandHistory;
inline constexpr ControlCommandPending commandPending;
inline constexpr ControlCommandWindow commandWindow;
inline constexpr ControlCommandUi commandUi;
inline constexpr ControlCommandReport commandReport;

inline constexpr ControlCommandRpc commandRpc;

inline constexpr const ControlCommandBase *commandList[] = {
    &commandMain, // Control::CommandMain,
    &commandGraph, // Control::CommandGraph,
    &commandFilter, // Control::CommandFilter,
    &commandFilterMode, // Control::CommandFilterMode,
    &commandBlock, // Control::CommandBlock,
    &commandProg, // Control::CommandProg,
    &commandGroup, // Control::CommandGroup,
    &commandConf, // Control::CommandConf,
    &commandBackup, // Control::CommandBackup,
    &commandZone, // Control::CommandZone,
    &commandRule, // Control::CommandRule,
    &commandAddr, // Control::CommandAddr,
    &commandDns, // Control::CommandDns,
    &commandPeriod, // Control::CommandPeriod,
    &commandProxy, // Control::CommandProxy,
    &commandScenario, // Control::CommandScenario,
    &commandSimulate, // Control::CommandSimulate,
    &commandConn, // Control::CommandConn,
    &commandTraffic, // Control::CommandTraffic,
    &commandHistory, // Control::CommandHistory,
    &commandPending, // Control::CommandPending,
    &commandWindow, // Control::CommandWindow,
    &commandUi, // Control::CommandUi,
    &commandReport, // Control::CommandReport,
};

const ControlCommandBase *commandByType(Control::Command command)
{
    return RpcManager::getProcessFunc<const ControlCommandBase>(
            command, commandList, Control::CommandMain, Control::CommandReport, &commandRpc);
}

bool checkCommandWindows(
        const ControlCommandBase *command, const QVariantList &args, ProcessCommandResult &r)
{
    if (!command->needsWindows(args) || !Fort::settings()->isService())
        return true;

    return ControlCommandUtil::setErrorResult(
            r, Control::ErrorNotRunning, "The service has no windows: run the tray process");
}

// The usage is of the invalid arguments
bool checkCommandArgs(
        const ControlCommandBase *command, const QVariantList &args, ProcessCommandResult &r)
{
    if (command->checkArgs(args, r))
        return true;

    if (r.errorCode == Control::ErrorNone) {
        ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument, r.errorMessage);
    }

    return false;
}

bool checkCommandAllowed(
        const ControlCommandBase *command, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (command->isAlwaysAllowed(p.args))
        return true;

    r.isReadOnly = command->isReadOnly(p.args);

    return ControlCommandUtil::checkCommandActionPassword(p, r);
}

bool runCommand(
        const ControlCommandBase *command, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (!checkCommandWindows(command, p.args, r) || !checkCommandArgs(command, p.args, r))
        return false;

    return checkCommandAllowed(command, p, r) && command->processCommand(p, r);
}

}

bool ControlCommandManager::processCommandClient(
        Control::Command command, QVariantList &args, ProcessCommandResult &r)
{
    const ControlCommandBase *controlCommand = commandByType(command);

    if (Fort::settings()->isJson() && !controlCommand->supportsJson(args)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "The command has no JSON output");
    }

    return controlCommand->processCommandClient(command, args, r);
}

bool ControlCommandManager::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const ControlCommandBase *command = commandByType(p.command);

    QVariantList args = p.args;

    // The RPC's arguments are its own
    r.isJson = (command != &commandRpc) && ControlCommandUtil::takeJsonArg(args);

    const ProcessCommandArgs commandArgs = {
        .worker = p.worker,
        .command = p.command,
        .requestId = p.requestId,
        .args = args,
    };

    const bool ok = runCommand(command, commandArgs, r);

    ControlCommandUtil::checkActionResult(r, ok, "The command failed");

    if (command == &commandRpc) {
        if (r.isSendResult) {
            p.worker->sendResult(p.requestId, r.ok, r.args);
        }
        return ok;
    }

    ControlCommandUtil::uncheckCommandActionPassword();

    r.ok = ok;

    if (!r.isResultDeferred) {
        sendResult(p.worker, p.requestId, r);
    }

    return ok;
}

void ControlCommandManager::sendResult(
        ControlWorker *w, quint32 requestId, const ProcessCommandResult &r)
{
    if (!w->isConnected())
        return;

    if (w->sendResult(requestId, r.ok, ControlCommandUtil::resultToVariants(r)))
        return;

    ProcessCommandResult errorResult;
    ControlCommandUtil::setErrorResult(errorResult, Control::ErrorTooLarge, "Too large result");

    w->sendResult(requestId, /*ok=*/false, ControlCommandUtil::resultToVariants(errorResult));
}
