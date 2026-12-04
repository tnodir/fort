#include "controlcommandproxy.h"

#include <conf/confproxymanager.h>
#include <conf/proxy.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

enum ProxyAction : qint8 {
    ProxyActionInvalid = -1,
    ProxyActionAdd = 0,
    ProxyActionDel,
};

QStringList proxyActionNames()
{
    // Sync with enum ProxyAction
    return { "add", "del" };
}

ProxyAction proxyActionByText(const QString &commandText)
{
    return ProxyAction(proxyActionNames().indexOf(commandText));
}

int proxyActionArgsCount(ProxyAction proxyAction)
{
    // The add action has the <host> and <port> arguments
    return (proxyAction == ProxyActionAdd) ? 4 : 2;
}

QStringList proxyTypeNames()
{
    QStringList list = Proxy::typeNames();

    for (QString &name : list) {
        name = name.toLower();
    }

    return list;
}

bool parseProxyAddress(ProcessCommandResult &r, Proxy &proxy, const QVariantList &args)
{
    proxy.name = args.value(1).toString();

    if (proxy.name.isEmpty()) {
        r.errorMessage = "<proxy-name> is empty";
        return false;
    }

    proxy.host = args.value(2).toString().trimmed();

    if (proxy.host.isEmpty()) {
        r.errorMessage = "<host> is empty";
        return false;
    }

    const QString portText = args.value(3).toString();
    const uint port = portText.toUInt();

    if (port == 0 || port > 0xFFFF) {
        r.errorMessage = "Invalid port: " + portText;
        return false;
    }

    proxy.port = port;

    return true;
}

bool fillProxyFields(ProcessCommandResult &r, Proxy &proxy, const QVariantList &args)
{
    const QStringList typeNames = proxyTypeNames();

    QVariantMap fields = {
        { "type", typeNames.value(proxy.type) },
        { "userName", proxy.userName },
        { "password", proxy.password },
        { "proxyLocals", bool(proxy.proxyLocals) },
        { "remoteDns", bool(proxy.remoteDns) },
        { "notes", proxy.notes },
    };

    if (!ControlCommandUtil::parseFieldArgs(args, 4, fields, r.errorMessage))
        return false;

    const int type = ControlCommandUtil::nameIndex(fields, "type", typeNames, r.errorMessage);
    if (type < 0)
        return false;

    proxy.type = ProxyType(type);
    proxy.userName = fields["userName"].toString();
    proxy.password = fields["password"].toString();
    proxy.proxyLocals = fields["proxyLocals"].toBool();
    proxy.remoteDns = fields["remoteDns"].toBool();
    proxy.notes = fields["notes"].toString();

    return true;
}

bool addProxy(ProcessCommandResult &r, const QVariantList &args)
{
    Proxy proxy;

    if (!parseProxyAddress(r, proxy, args) || !fillProxyFields(r, proxy, args))
        return false;

    if (!confProxyManager()->addOrUpdateProxy(proxy)) {
        r.errorMessage = "Cannot add the Proxy";
        return false;
    }

    r.errorMessage = QString::number(proxy.proxyId);

    return true;
}

quint8 argProxyId(const QVariantList &args)
{
    const uint proxyId = args.value(1).toUInt();

    return (proxyId <= uint(ConfUtil::proxyMaxCount())) ? proxyId : 0;
}

bool deleteProxy(ProcessCommandResult &r, const QVariantList &args)
{
    auto confProxyManager = Fort::confProxyManager();

    const quint8 proxyId = argProxyId(args);

    if (proxyId == 0 || confProxyManager->proxyNameById(proxyId).isEmpty()) {
        ControlCommandUtil::setErrorResult(r, "Proxy not found");
        return true;
    }

    return confProxyManager->deleteProxy(proxyId);
}

}

bool ControlCommandProxy::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ProxyAction proxyAction = proxyActionByText(p.args.value(0).toString());

    if (proxyAction == ProxyActionInvalid || p.args.size() < proxyActionArgsCount(proxyAction)) {
        r.errorMessage = "Usage: proxy add <proxy-name> <host> <port> [<key>=<value>...]"
                         " | proxy del <proxy-id>;"
                         " <key>: type (socks5|http), userName, password, proxyLocals, remoteDns,"
                         " notes";
        return false;
    }

    if (!ControlCommandUtil::checkCommandActionPassword(r, proxyAction))
        return false;

    return (proxyAction == ProxyActionAdd) ? addProxy(r, p.args) : deleteProxy(r, p.args);
}
