#include "connhistorycontroller.h"

#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <stat/conntrafmanager.h>

using namespace Fort;

ConnHistoryController::ConnHistoryController(QObject *parent) : BaseController(parent) { }

QString ConnHistoryController::errorTitle() const
{
    return tr("Connections History");
}

bool ConnHistoryController::saveHistEnabled(bool enabled)
{
    // A not saved value is dropped with its options
    IniOptions ini(settings());
    ini.setHistEnabled(enabled);

    return confManager()->saveIniChanged(ini);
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
