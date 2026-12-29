#include "proxiescontroller.h"

#include <conf/confproxymanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>

using namespace Fort;

ProxiesController::ProxiesController(QObject *parent) : BaseController(parent) { }

QString ProxiesController::errorTitle() const
{
    return tr("Proxy Configuration Error");
}

bool ProxiesController::addOrUpdateProxy(Proxy &proxy)
{
    return checkResult(confProxyManager()->addOrUpdateProxy(proxy), tr("Cannot edit Proxy"));
}

void ProxiesController::deleteProxy(int proxyId)
{
    checkResult(confProxyManager()->deleteProxy(proxyId), tr("Cannot delete Proxy"));
}

bool ProxiesController::updateProxyName(int proxyId, const QString &name)
{
    return checkResult(
            confProxyManager()->updateProxyName(proxyId, name), tr("Cannot update Proxy's name"));
}

void ProxiesController::setDefaultProxyId(int proxyId)
{
    DefaultProxy defaultProxy = conf().defaultProxy();
    defaultProxy.proxyId = proxyId;

    setDefaultProxy(defaultProxy);
}

void ProxiesController::setDefaultProxyAllPrograms(bool allPrograms)
{
    DefaultProxy defaultProxy = conf().defaultProxy();
    defaultProxy.allPrograms = allPrograms;

    setDefaultProxy(defaultProxy);
}

void ProxiesController::setDefaultProxy(const DefaultProxy &defaultProxy)
{
    checkResult(confProxyManager()->setDefaultProxy(defaultProxy), tr("Cannot set Default Proxy"));
}
