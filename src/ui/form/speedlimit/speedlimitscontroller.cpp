#include "speedlimitscontroller.h"

#include <conf/confspeedlimitmanager.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <model/speedlimitlistmodel.h>

using namespace Fort;

SpeedLimitsController::SpeedLimitsController(QObject *parent) : BaseController(parent) { }

QString SpeedLimitsController::errorTitle() const
{
    return tr("Speed Limit Configuration Error");
}

bool SpeedLimitsController::addOrUpdateSpeedLimit(SpeedLimit &limit)
{
    return checkResult(
            confSpeedLimitManager()->addOrUpdateSpeedLimit(limit), tr("Cannot edit Speed Limit"));
}

void SpeedLimitsController::deleteSpeedLimit(int limitId)
{
    checkResult(
            confSpeedLimitManager()->deleteSpeedLimit(limitId), tr("Cannot delete Speed Limit"));
}

bool SpeedLimitsController::updateSpeedLimitName(int limitId, const QString &name)
{
    return checkResult(confSpeedLimitManager()->updateSpeedLimitName(limitId, name),
            tr("Cannot update Speed Limit's name"));
}

void SpeedLimitsController::readSpeedLimitStatus()
{
    QByteArray buf;

    if (!driverManager()->readSpeedLimitStatus(buf)) {
        buf.clear();
    }

    speedLimitListModel()->setStatusData(buf);
}

void SpeedLimitsController::clearSpeedLimitStatus()
{
    speedLimitListModel()->setStatusData({});
}
