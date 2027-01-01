#include "setupwizardcontroller.h"

#include <conf/confmanager.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

SetupWizardController::SetupWizardController(QObject *parent) : OptionsController(parent)
{
    // Before the pages' slots, which write their differences from the saved conf
    connect(this, &OptionsController::aboutToSave, this, &SetupWizardController::refreshConfToEdit);

    // Not set yet on the first run: it's set on the window's closing
    if (!Fort::ini().setupWizardShown()) {
        connect(this, &OptionsController::saved, windowManager(), &WindowManager::exposeMainWindow);
    }
}

void SetupWizardController::saveWizardShown()
{
    auto &ini = Fort::ini();

    if (ini.setupWizardShown())
        return;

    ini.setSetupWizardShown(true);

    confManager()->saveIni();
}

void SetupWizardController::closeWindow()
{
    windowManager()->closeSetupWizardWindow();
}

void SetupWizardController::refreshConfToEdit()
{
    resetConfToEdit(); // edited by a failed save
    initConfToEdit();
}
