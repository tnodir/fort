#include "programscontroller.h"

#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/applistmodel.h>
#include <task/taskinfoapppurger.h>
#include <task/taskmanager.h>
#include <util/conf/confutil.h>

using namespace Fort;

namespace {

void showErrorMessage(const QString &errorMessage)
{
    windowManager()->showErrorBox(errorMessage, ProgramsController::tr("App Configuration Error"));
}

}

ProgramsController::ProgramsController(QObject *parent) :
    BaseController(parent), m_appListModel(new AppListModel(this))
{
}

void ProgramsController::initialize()
{
    appListModel()->initialize();
}

void ProgramsController::updateAppsBlocked(const QVector<qint64> &appIdList, App::Action action)
{
    if (!confAppManager()->updateAppsBlocked(appIdList, action)) {
        showErrorMessage(tr("Cannot update program's state"));
    }
}

void ProgramsController::updateAppsTimer(const QVector<qint64> &appIdList, int minutes)
{
    if (!confAppManager()->updateAppsTimer(appIdList, minutes)) {
        showErrorMessage(tr("Cannot update program's state"));
    }
}

void ProgramsController::updateAppsGroup(
        const QVector<qint64> &appIdList, quint8 groupId, bool enabled)
{
    if (!confAppManager()->updateAppsGroup(appIdList, groupId, enabled)) {
        showErrorMessage(tr("Cannot update program's state"));
    }
}

void ProgramsController::addAppsRule(const QVector<qint64> &appIdList, quint16 ruleId)
{
    if (confAppManager()->addAppsRule(appIdList, ruleId))
        return;

    const qint64 fullAppId = confAppManager()->ruleSetFullAppId();
    if (fullAppId != 0) {
        const App app = confAppManager()->appById(fullAppId);
        const QString appName = !app.appName.isEmpty() ? app.appName
                : !app.appOriginPath.isEmpty()         ? app.appOriginPath
                                                       : QString::number(fullAppId);
        showErrorMessage(tr("Cannot add rule: %1 already has the maximum number of rules (%2).")
                                 .arg(appName)
                                 .arg(ConfUtil::ruleSetMaxCount()));
        return;
    }

    showErrorMessage(tr("Cannot update program's state"));
}

void ProgramsController::updateAppsProxy(const QVector<qint64> &appIdList, quint8 proxyId)
{
    if (!confAppManager()->updateAppsProxy(appIdList, proxyId)) {
        showErrorMessage(tr("Cannot update program's state"));
    }
}

void ProgramsController::deleteApps(const QVector<qint64> &appIdList)
{
    if (!confAppManager()->deleteApps(appIdList)) {
        showErrorMessage(tr("Cannot delete program"));
    }
}

void ProgramsController::deleteAlertedApps()
{
    confAppManager()->deleteAlertedApps();
}

void ProgramsController::clearAlerts()
{
    confAppManager()->clearAlerts();
}

void ProgramsController::purgeApps()
{
    taskManager()->runTask(TaskInfo::AppPurger);
}
