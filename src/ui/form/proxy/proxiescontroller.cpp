#include "proxiescontroller.h"

#include <conf/confproxymanager.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

namespace {

void showErrorMessage(const QString &errorMessage)
{
    windowManager()->showErrorBox(errorMessage, ProxiesController::tr("Proxy Configuration Error"));
}

}

ProxiesController::ProxiesController(QObject *parent) : BaseController(parent) { }

bool ProxiesController::addOrUpdateProxy(Proxy &proxy)
{
    if (!confProxyManager()->addOrUpdateProxy(proxy)) {
        showErrorMessage(tr("Cannot edit Proxy"));
        return false;
    }
    return true;
}

void ProxiesController::deleteProxy(int proxyId)
{
    if (!confProxyManager()->deleteProxy(proxyId)) {
        showErrorMessage(tr("Cannot delete Proxy"));
    }
}

bool ProxiesController::updateProxyName(int proxyId, const QString &name)
{
    if (!confProxyManager()->updateProxyName(proxyId, name)) {
        showErrorMessage(tr("Cannot update Proxy's name"));
        return false;
    }
    return true;
}
