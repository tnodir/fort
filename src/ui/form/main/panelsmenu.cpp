#include "panelsmenu.h"

#include <QAction>

#include <form/controls/menuutil.h>
#include <form/formpointer.h>
#include <form/tray/trayicon.h>
#include <form/tray/traymenu.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

// By the tray menu's order; WindowNone is a separator
inline constexpr WindowCode panelCodes[] = {
    WindowPrograms,
    WindowRules,
    WindowZones,
    WindowNone,
    WindowGroups,
    WindowSpeedLimits,
    WindowProxies,
    WindowBinds,
    WindowTimePeriods,
    WindowScenarios,
    WindowPublishers,
    WindowServices,
    WindowNone,
    WindowOverview,
    WindowTraffic,
    WindowActivity,
    WindowConnections,
    WindowConnHistory,
};

constexpr quint32 panelCodesMask()
{
    quint32 mask = 0;
    for (const WindowCode code : panelCodes) {
        mask |= code;
    }
    return mask;
}

static_assert(panelCodesMask() == WindowDockable, "panelCodes[] must list the WindowDockable");

WindowCode actionWindowCode(const QAction *action)
{
    return WindowCode(action->data().toUInt());
}

}

PanelsMenu::PanelsMenu(QWidget *parent) : QMenu(parent)
{
    setupUi();

    connect(this, &QMenu::aboutToShow, this, &PanelsMenu::updateActions);
    connect(this, &QMenu::triggered, this, &PanelsMenu::onActionTriggered);

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &PanelsMenu::retranslateUi);
    retranslateUi();
}

void PanelsMenu::retranslateUi()
{
    setTitle(tr("Panels"));
}

void PanelsMenu::setupUi()
{
    setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    setIcon(IconCache::icon(":/icons/plus.png"));

    for (const WindowCode code : panelCodes) {
        if (code == WindowNone) {
            addSeparator();
        } else {
            addPanelAction(code);
        }
    }
}

void PanelsMenu::addPanelAction(WindowCode code)
{
    // Without an icon: the style draws no check box beside it
    const auto trayAction = windowManager()->trayIcon()->menu()->windowAction(code);

    auto a = MenuUtil::addAction(this, { .userData = code, .checkable = true });
    a->setObjectName(trayAction->objectName());
}

void PanelsMenu::updateActions()
{
    const auto windowManager = Fort::windowManager();
    const auto trayMenu = windowManager->trayIcon()->menu();

    const auto actions = this->actions();
    for (QAction *a : actions) {
        if (a->isSeparator())
            continue;

        const WindowCode code = actionWindowCode(a);
        const auto trayAction = trayMenu->windowAction(code);

        a->setText(trayAction->text());
        a->setEnabled(trayAction->isEnabled());
        a->setChecked(windowManager->formByCode(code).dock());
    }
}

void PanelsMenu::onActionTriggered(const QAction *action)
{
    const WindowCode code = actionWindowCode(action);

    if (action->isChecked()) {
        windowManager()->dockWindowByCode(code);
    } else {
        windowManager()->closeWindowByCode(code);
    }
}
