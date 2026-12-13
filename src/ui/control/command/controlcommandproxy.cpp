#include "controlcommandproxy.h"

#include <conf/confproxymanager.h>
#include <conf/proxy.h>
#include <fortglobal.h>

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

void fillProxyAddress(Proxy &proxy, const QVariantList &args)
{
    proxy.name = args.value(1).toString();
    proxy.host = args.value(2).toString().trimmed();
    proxy.port = args.value(3).toString().toUShort(); // 0 when invalid
}

bool fillProxyFields(ProcessCommandResult &r, Proxy &proxy, const QVariantList &args)
{
    const QStringList typeNames = proxyTypeNames();

    QVariantMap fields = {
        { "type", typeNames.value(proxy.type) },
        { "userName", proxy.userName },
        { "password", proxy.password },
        { "proxyLocals", bool(proxy.proxyLocals) },
        { "proxyUdp", bool(proxy.proxyUdp) },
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
    proxy.proxyUdp = fields["proxyUdp"].toBool();
    proxy.notes = fields["notes"].toString();

    return true;
}

QString proxyFieldError(Proxy::Field field, const QVariantList &args)
{
    switch (field) {
    case Proxy::FieldName:
        return "<proxy-name> is empty";
    case Proxy::FieldHost:
        return "<host> is empty";
    case Proxy::FieldPort:
        return "Invalid port: " + args.value(3).toString();
    case Proxy::FieldUserName:
        return "Too long SOCKS5 user name";
    default:
        return "Too long SOCKS5 password";
    }
}

bool checkProxyFields(ProcessCommandResult &r, const Proxy &proxy, const QVariantList &args)
{
    const Proxy::Field field = proxy.validate();
    if (field == Proxy::FieldNone)
        return true;

    r.errorMessage = proxyFieldError(field, args);

    return false;
}

bool addProxy(ProcessCommandResult &r, const QVariantList &args)
{
    Proxy proxy;
    fillProxyAddress(proxy, args);

    if (!fillProxyFields(r, proxy, args) || !checkProxyFields(r, proxy, args))
        return false;

    if (!confProxyManager()->addOrUpdateProxy(proxy)) {
        r.errorMessage = "Cannot add the Proxy";
        return false;
    }

    r.errorMessage = QString::number(proxy.proxyId);

    return true;
}

bool deleteProxy(ProcessCommandResult &r, const QVariantList &args)
{
    const uint proxyId = args.value(1).toUInt();

    if (!ControlCommandUtil::proxyExists(proxyId)) {
        ControlCommandUtil::setErrorResult(r, "Proxy not found");
        return true;
    }

    if (!Fort::confProxyManager()->deleteProxy(proxyId)) {
        r.errorMessage = "Cannot delete the Proxy";
        return false;
    }

    return true;
}

}

bool ControlCommandProxy::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ProxyAction proxyAction = proxyActionByText(p.args.value(0).toString());

    if (proxyAction == ProxyActionInvalid || p.args.size() < proxyActionArgsCount(proxyAction)) {
        r.errorMessage = "Usage: proxy add <proxy-name> <host> <port> [<key>=<value>...]"
                         " | proxy del <proxy-id>;"
                         " <key>: type (socks5|http), userName, password, proxyLocals, proxyUdp,"
                         " notes";
        return false;
    }

    if (!ControlCommandUtil::checkCommandActionPassword(r, proxyAction))
        return false;

    return (proxyAction == ProxyActionAdd) ? addProxy(r, p.args) : deleteProxy(r, p.args);
}
