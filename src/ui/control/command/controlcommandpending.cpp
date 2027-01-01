#include "controlcommandpending.h"

#include <fortglobal.h>
#include <model/apppendingconnsearchmodel.h>
#include <model/pendingconnsearchmodel.h>
#include <stat/pendingconnmanager.h>

#include "controlcommandconn.h"
#include "controlcommandutil.h"

using namespace Fort;

namespace {

enum PendingAction : qint8 {
    PendingActionInvalid = -1,
    PendingActionList = 0,
    PendingActionAllow,
    PendingActionBlock,
    PendingActionContinue,
    PendingActionAllowProc,
};

QStringList pendingActionNames()
{
    // Sync with enum PendingAction
    return { "list", "allow", "block", "continue", "allow-proc" };
}

PendingAction pendingActionByText(const QString &commandText)
{
    return PendingAction(pendingActionNames().indexOf(commandText));
}

int pendingActionArgsCount(PendingAction pendingAction)
{
    // The list action's <app-path> is optional
    return (pendingAction == PendingActionList) ? 1 : 2;
}

QStringList decisionNames()
{
    // Sync with enum PendingConnManager::ConnDecision
    return { "block", "allow", "continue" };
}

bool listPendingConns(ProcessCommandResult &r, const QVariantList &args)
{
    const auto model =
            ControlCommandConn::createConnModel<PendingConnSearchModel, AppPendingConnSearchModel>(
                    args.value(1).toString().trimmed());

    QVector<ConnRow> connRows;
    model->loadConnRows(/*connIdFrom=*/0, connRows);

    return ControlCommandConn::setConnsResult(r, connRows);
}

// The pending connection of the <conn-id> argument, its id is 0 when not found
ConnRow pendingConnRow(const QVariantList &args)
{
    const qint64 connId = args.value(1).toLongLong();
    if (connId <= 0)
        return {};

    PendingConnSearchModel model;

    QVector<ConnRow> connRows;
    model.loadConnRows(connId - 1, connRows, /*count=*/1);

    const ConnRow connRow = connRows.value(0);

    return (connRow.connId == connId) ? connRow : ConnRow();
}

bool checkPendingConnFound(ProcessCommandResult &r, const ConnRow &connRow)
{
    if (connRow.connId == 0) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound,
                "Pending connection not found", "List them: pending list");
    }

    return true;
}

bool decidePendingConn(ProcessCommandResult &r, const QVariantList &args)
{
    const ConnRow connRow = pendingConnRow(args);
    if (!checkPendingConnFound(r, connRow))
        return false;

    const auto decision =
            PendingConnManager::ConnDecision(decisionNames().indexOf(args.value(0).toString()));

    // The inbound one's flow id is changed by its re-injection
    if (decision == PendingConnManager::ConnAllow && connRow.inbound) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "The inbound connection can't be allowed once");
    }

    return ControlCommandUtil::checkActionResult(r,
            pendingConnManager()->decideConn(connRow.connId, decision),
            "Cannot decide the connection");
}

bool allowPendingConnProcess(ProcessCommandResult &r, const QVariantList &args)
{
    const ConnRow connRow = pendingConnRow(args);
    if (!checkPendingConnFound(r, connRow))
        return false;

    // 0 - till the process's exit
    bool ok = true;
    const quint32 seconds = (args.size() > 2) ? args[2].toUInt(&ok) : 0;
    if (!ok) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid <seconds>: " + args[2].toString());
    }

    return ControlCommandUtil::checkActionResult(r,
            pendingConnManager()->allowProcess(connRow.pid, seconds), "Cannot allow the process");
}

bool processPendingAction(
        ProcessCommandResult &r, const QVariantList &args, PendingAction pendingAction)
{
    switch (pendingAction) {
    case PendingActionList:
        return listPendingConns(r, args);
    case PendingActionAllowProc:
        return allowPendingConnProcess(r, args);
    default:
        return decidePendingConn(r, args);
    }
}

}

ControlCommandHelp ControlCommandPending::help() const
{
    return {
        .summary = "List and decide the paused connections of Ask to Connect",
        .usages = { "pending list [<app-path>]", "pending allow|block|continue <conn-id>",
                "pending allow-proc <conn-id> [<seconds>]" },
        .notes = { "<seconds>: 0 is till the process's exit" },
    };
}

bool ControlCommandPending::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const PendingAction pendingAction = pendingActionByText(args.value(0).toString());

    if (pendingAction == PendingActionInvalid
            || args.size() < pendingActionArgsCount(pendingAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandPending::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const PendingAction pendingAction = pendingActionByText(p.args.value(0).toString());

    return processPendingAction(r, p.args, pendingAction);
}

bool ControlCommandPending::isReadOnly(const QVariantList &args) const
{
    return pendingActionByText(args.value(0).toString()) == PendingActionList;
}
