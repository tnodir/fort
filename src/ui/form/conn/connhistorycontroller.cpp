#include "connhistorycontroller.h"

#include <fortglobal.h>
#include <stat/conntrafmanager.h>

using namespace Fort;

ConnHistoryController::ConnHistoryController(QObject *parent) : BaseController(parent) { }

QString ConnHistoryController::errorTitle() const
{
    return tr("Connections History");
}

void ConnHistoryController::clearHistory()
{
    checkResult(connTrafManager()->clearHistory(), tr("Cannot clear the history"));
}

void ConnHistoryController::clearAppHistory(const QString &appPath)
{
    checkResult(
            connTrafManager()->clearAppHistory(appPath), tr("Cannot remove the program's history"));
}
