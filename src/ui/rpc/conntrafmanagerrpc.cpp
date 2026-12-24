#include "conntrafmanagerrpc.h"

#include <sqlite/sqlitedb.h>

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>
#include <util/fileutil.h>

using namespace Fort;

namespace {

inline bool processConnTrafManagerRpcResult(
        ConnTrafManager *connTrafManager, const ProcessCommandArgs &p)
{
    switch (p.command) {
    case Control::Rpc_ConnTrafManager_clearHistory:
        return connTrafManager->clearHistory();
    case Control::Rpc_ConnTrafManager_clearAppHistory:
        return connTrafManager->clearAppHistory(p.args.value(0).toString());
    default:
        return false;
    }
}

}

ConnTrafManagerRpc::ConnTrafManagerRpc(const QString &filePath, QObject *parent) :
    ConnTrafManager(filePath, parent, SqliteDb::OpenDefaultReadOnly)
{
}

void ConnTrafManagerRpc::setUp()
{
    // Before the other receivers, which read the DB
    connect(this, &ConnTrafManager::historyChanged, this, &ConnTrafManagerRpc::openCreatedDb);

    openCreatedDb();
}

// The service creates the file, when the history is enabled
void ConnTrafManagerRpc::openCreatedDb()
{
    if (sqliteDb()->isOpened() || !FileUtil::fileExists(sqliteDb()->filePath()))
        return;

    openDb();
}

bool ConnTrafManagerRpc::clearHistory()
{
    return rpcManager()->doOnServer(Control::Rpc_ConnTrafManager_clearHistory, {},
            /*resArgs=*/nullptr, ControlWorker::clearWaitMsecs);
}

bool ConnTrafManagerRpc::clearAppHistory(const QString &appPath)
{
    return rpcManager()->doOnServer(Control::Rpc_ConnTrafManager_clearAppHistory, { appPath },
            /*resArgs=*/nullptr, ControlWorker::clearWaitMsecs);
}

bool ConnTrafManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto connTrafManager = Fort::connTrafManager();

    switch (p.command) {
    case Control::Rpc_ConnTrafManager_historyChanged: {
        emit connTrafManager->historyChanged();
        return true;
    }
    default: {
        r.ok = processConnTrafManagerRpcResult(connTrafManager, p);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConnTrafManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    connect(connTrafManager(), &ConnTrafManager::historyChanged, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConnTrafManager_historyChanged); });
}
