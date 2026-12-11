#include "basecontroller.h"

#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>

BaseController::BaseController(QObject *parent) : QObject(parent)
{
    connect(Fort::translationManager(), &TranslationManager::languageChanged, this,
            &BaseController::retranslateUi);
}

bool BaseController::checkResult(bool ok, const QString &errorMessage) const
{
    if (!ok) {
        Fort::windowManager()->showErrorBox(errorMessage, errorTitle());
    }
    return ok;
}
