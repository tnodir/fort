#include "overviewcontroller.h"

#include <form/opt/pages/optmainpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "overviewmodel.h"

using namespace Fort;

OverviewController::OverviewController(QObject *parent) :
    BaseController(parent), m_overviewModel(new OverviewModel(this))
{
}

void OverviewController::initialize()
{
    overviewModel()->initialize();
}

void OverviewController::activateItem(int row)
{
    auto windowManager = Fort::windowManager();

    // Copied: the model may be reset while the password is asked
    const ProblemItem item = overviewModel()->itemAt(row);

    switch (item.type) {
    case ProblemItem::TypeDriver: {
        windowManager->showInstallationWindow();
    } break;
    case ProblemItem::TypeFilter: {
        windowManager->showOptionsWindowTab(OptMainPage::TabOptions);
    } break;
    case ProblemItem::TypeDns: {
        windowManager->showOptionsWindowTab(OptMainPage::TabDns);
    } break;
    case ProblemItem::TypeZone: {
        windowManager->showZonesWindowZone(item.zoneId);
    } break;
    case ProblemItem::TypeAlerts: {
        windowManager->showProgramAlertWindow();
    } break;
    }
}
