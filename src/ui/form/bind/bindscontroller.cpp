#include "bindscontroller.h"

#include <conf/confbindmanager.h>
#include <fortglobal.h>

using namespace Fort;

BindsController::BindsController(QObject *parent) : BaseController(parent) { }

QString BindsController::errorTitle() const
{
    return tr("Interface Configuration Error");
}

bool BindsController::addOrUpdateBind(Bind &bind)
{
    return checkResult(confBindManager()->addOrUpdateBind(bind), tr("Cannot edit Interface"));
}

void BindsController::deleteBind(int bindId)
{
    checkResult(confBindManager()->deleteBind(bindId), tr("Cannot delete Interface"));
}
