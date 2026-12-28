#include "drivermanagerrpc.h"

#include <control/controlworker.h>
#include <driver/drivercommon.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>

using namespace Fort;

DriverManagerRpc::DriverManagerRpc(QObject *parent) : DriverManager(parent, /*useDevice=*/false) { }

void DriverManagerRpc::setIsDeviceOpened(bool v)
{
    if (m_isDeviceOpened != v) {
        m_isDeviceOpened = v;
        emit isDeviceOpenedChanged();
    }
}

void DriverManagerRpc::updateState(quint32 errorCode, bool isDeviceOpened)
{
    setIsDeviceOpened(isDeviceOpened);
    setErrorCode(errorCode);
}

bool DriverManagerRpc::openDevice()
{
    return false;
}

bool DriverManagerRpc::closeDevice(quint32 errorCode)
{
    updateState(errorCode, /*isDeviceOpened=*/false);

    return false;
}

bool DriverManagerRpc::readSpeedLimitStatus(QByteArray &buf)
{
    // It's polled, so don't show the "Service isn't available" error box
    if (!isDeviceOpened() || !rpcManager()->client()->isConnected())
        return false;

    QVariantList resArgs;

    if (!rpcManager()->doOnServer(Control::Rpc_DriverManager_readSpeedLimitStatus, {}, &resArgs))
        return false;

    buf = resArgs.value(0).toByteArray();

    return true;
}

QVariantList DriverManagerRpc::updateState_args()
{
    auto driverManager = Fort::driverManager();

    return { driverManager->errorCode(), driverManager->isDeviceOpened() };
}

bool DriverManagerRpc::processInitClient(ControlWorker *w)
{
    return w->sendCommand(Control::Rpc_DriverManager_updateState, updateState_args());
}

bool DriverManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto driverManager = Fort::driverManager();

    switch (p.command) {
    case Control::Rpc_DriverManager_updateState: {
        if (auto dm = qobject_cast<DriverManagerRpc *>(driverManager)) {
            dm->updateState(p.args.value(0).toUInt(), p.args.value(1).toBool());
        }
        return true;
    }
    case Control::Rpc_DriverManager_readSpeedLimitStatus: {
        QByteArray buf;
        r.ok = driverManager->readSpeedLimitStatus(buf);
        r.args = { buf };
        r.isSendResult = true;
        return true;
    }
    default:
        return false;
    }
}

void DriverManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto driverManager = Fort::driverManager();

    const auto updateClientStates = [=] {
        rpcManager->invokeOnClients(
                Control::Rpc_DriverManager_updateState, DriverManagerRpc::updateState_args());
    };

    connect(driverManager, &DriverManager::errorCodeChanged, rpcManager, updateClientStates);
    connect(driverManager, &DriverManager::isDeviceOpenedChanged, rpcManager, updateClientStates);
}

void DriverManagerRpc::setupClientSignals(RpcManager *rpcManager)
{
    auto driverManager = Fort::driverManager();

    const auto setServiceStopped = [=] {
        driverManager->closeDevice(DriverCommon::serviceStoppedErrorCode());
    };

    connect(rpcManager->client(), &ControlWorker::disconnected, driverManager, setServiceStopped);

    setServiceStopped(); // till the connected service sends its state
}
