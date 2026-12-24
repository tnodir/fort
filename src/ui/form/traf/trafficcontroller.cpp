#include "trafficcontroller.h"

#include <fortglobal.h>
#include <stat/statmanager.h>

using namespace Fort;

TrafficController::TrafficController(QObject *parent) : BaseController(parent) { }

void TrafficController::flushTraffic()
{
    statManager()->flushMasterTraffic();
}

void TrafficController::clearTraffic()
{
    statManager()->clearTraffic();
}

void TrafficController::deleteStatApp(const StatApp &app)
{
    statManager()->deleteStatApp(app);
}

void TrafficController::resetAppTotals()
{
    statManager()->resetAppTrafTotals();
}
