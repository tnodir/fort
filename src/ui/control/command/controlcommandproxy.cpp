#include "controlcommandproxy.h"

#include <QDateTime>

#include <conf/confproxymanager.h>
#include <conf/firewallconf.h>
#include <conf/proxy.h>
#include <fortglobal.h>
#include <proxy/proxymanager.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum ProxyAction : qint8 {
    ProxyActionInvalid = -1,
    ProxyActionAdd = 0,
    ProxyActionDel,
    ProxyActionGet,
    ProxyActionDefault,
    ProxyActionReport,
    ProxyActionList,
};

// By ProxyRelayStatus::State
inline constexpr const char *relayStateNames[] = {
    "stopped",
    "running",
    "running-with-errors",
    "error",
};

static_assert(std::size(relayStateNames) == ProxyRelayStatus::StateCount);

QStringList proxyActionNames()
{
    // Sync with enum ProxyAction
    return { "add", "del", "get", "default", "report", "list" };
}

ProxyAction proxyActionByText(const QString &commandText)
{
    return ProxyAction(proxyActionNames().indexOf(commandText));
}

int proxyActionArgsCount(ProxyAction proxyAction)
{
    switch (proxyAction) {
    case ProxyActionAdd:
        return 4; // with the <host> and <port> arguments
    case ProxyActionReport:
    case ProxyActionList:
        return 1;
    default:
        return 2;
    }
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

// Without the password: it isn't printed
QVariantMap proxyFields(const Proxy &proxy)
{
    return {
        { "type", proxyTypeNames().value(proxy.type) },
        { "userName", proxy.userName },
        { "proxyLocals", bool(proxy.proxyLocals) },
        { "filterLocalhost", bool(proxy.filterLocalhost) },
        { "proxyIPv6", bool(proxy.proxyIPv6) },
        { "proxyUdp", bool(proxy.proxyUdp) },
        { "proxyDns", bool(proxy.proxyDns) },
        { "acceptZones", ControlCommandUtil::maskIds(proxy.zones.accept_mask) },
        { "rejectZones", ControlCommandUtil::maskIds(proxy.zones.reject_mask) },
        { "notes", proxy.notes },
    };
}

bool fillProxyFields(ProcessCommandResult &r, Proxy &proxy, const QVariantList &args)
{
    QVariantMap fields = proxyFields(proxy);
    fields.insert("password", proxy.password);

    if (!ControlCommandUtil::parseFieldArgs(args, 4, fields, r))
        return false;

    const int type = ControlCommandUtil::nameIndex(fields, "type", proxyTypeNames(), r);
    if (type < 0)
        return false;

    proxy.type = ProxyType(type);
    proxy.userName = fields["userName"].toString();
    proxy.password = fields["password"].toString();
    proxy.proxyLocals = fields["proxyLocals"].toBool();
    proxy.filterLocalhost = fields["filterLocalhost"].toBool();
    proxy.proxyIPv6 = fields["proxyIPv6"].toBool();
    proxy.proxyUdp = fields["proxyUdp"].toBool();
    proxy.proxyDns = fields["proxyDns"].toBool();
    proxy.zones.accept_mask = ControlCommandUtil::idsMask(fields["acceptZones"]);
    proxy.zones.reject_mask = ControlCommandUtil::idsMask(fields["rejectZones"]);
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

    return ControlCommandUtil::setErrorResult(
            r, Control::ErrorInvalidArgument, proxyFieldError(field, args));
}

bool addProxy(ProcessCommandResult &r, const QVariantList &args)
{
    Proxy proxy;
    fillProxyAddress(proxy, args);

    if (!fillProxyFields(r, proxy, args) || !checkProxyFields(r, proxy, args))
        return false;

    if (!confProxyManager()->addOrUpdateProxy(proxy)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Cannot add the Proxy");
    }

    return ControlCommandUtil::setIdResult(r, proxy.proxyId);
}

quint8 argProxyId(ProcessCommandResult &r, const QVariantList &args)
{
    return ControlObjectUtil::findId(ControlObjectUtil::ObjectProxy, args.value(1).toString(), r);
}

bool deleteProxy(ProcessCommandResult &r, const QVariantList &args)
{
    const quint8 proxyId = argProxyId(r, args);

    if (proxyId == 0) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    return ControlCommandUtil::checkActionResult(
            r, confProxyManager()->deleteProxy(proxyId), "Cannot delete the Proxy");
}

bool setDefaultProxy(ProcessCommandResult &r, const QVariantList &args)
{
    QVariantMap fields = { { "allPrograms", Fort::conf().defaultProxy().allPrograms } };

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    const bool isOff = (args.value(1).toString() == "off");
    const quint8 proxyId = isOff ? 0 : argProxyId(r, args);

    if (!isOff && proxyId == 0) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    const DefaultProxy defaultProxy = {
        .allPrograms = fields["allPrograms"].toBool(),
        .proxyId = proxyId,
    };

    return ControlCommandUtil::checkActionResult(
            r, confProxyManager()->setDefaultProxy(defaultProxy), "Cannot set the Default Proxy");
}

QVariantMap proxyObject(const Proxy &proxy)
{
    const DefaultProxy &defaultProxy = Fort::conf().defaultProxy();

    QVariantMap fields = proxyFields(proxy);
    fields.insert("name", proxy.name);
    fields.insert("host", proxy.host);
    fields.insert("port", proxy.port);
    fields.insert("default", proxy.proxyId == defaultProxy.proxyId);
    fields.insert("allPrograms", proxy.proxyId == defaultProxy.unsetProxyId());
    fields.insert("id", QVariant::fromValue(proxy.proxyId));

    return fields;
}

bool loadProxyByArg(ProcessCommandResult &r, Proxy &proxy, const QVariantList &args)
{
    return ControlObjectUtil::loadObject(
            ControlObjectUtil::ObjectProxy, args.value(1).toString(),
            [&](int id) { return confProxyManager()->loadProxyById(proxy, id); }, r);
}

bool getProxyFields(ProcessCommandResult &r, const QVariantList &args)
{
    Proxy proxy;

    if (!loadProxyByArg(r, proxy, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    return ControlCommandUtil::setObjectResult(r, proxyObject(proxy));
}

bool listProxies(ProcessCommandResult &r)
{
    return ControlCommandUtil::listObjects(
            r, [](const auto &func) { return confProxyManager()->walkProxies(func); }, proxyObject);
}

QVariantMap proxyStateFields(const ProxyRelayProxyState &state)
{
    return {
        { "proxy", int(state.proxyId) },
        { "tcp", int(state.tunnelsCount) },
        { "udp", int(state.udpAssocsCount) },
        { "udpRefused", state.udpRefused },
        { "failed", state.failed },
        { "errorTime", state.errorTime / 1000 },
        { "error", state.errorMessage },
    };
}

// Empty when the relay isn't running at all
QString notListeningText(const ProxyRelayStatus &status)
{
    return (status.state() == ProxyRelayStatus::StateRunningWithErrors) ? status.offListenersText()
                                                                        : QString();
}

QVariantMap relayStatusDetails(const ProxyRelayStatus &status)
{
    QVariantList proxies;
    for (const ProxyRelayProxyState &state : status.proxyStates) {
        proxies.append(proxyStateFields(state));
    }

    return {
        { "notListening", notListeningText(status) },
        { "unresolved", ControlCommandUtil::maskIds(status.unresolvedMask) },
        { "proxies", proxies },
        { "error", status.errorMessage },
    };
}

// "proxy 2: tcp 3, udp 0; udp not supported; failed: 2026-12-14 12:30:05 SOCKS5 authentication
// failed"
QString proxyStateLine(const ProxyRelayProxyState &state)
{
    QString line = QString("proxy %1: tcp %2, udp %3")
                           .arg(QString::number(state.proxyId), QString::number(state.tunnelsCount),
                                   QString::number(state.udpAssocsCount));

    if (state.udpRefused) {
        line += "; udp not supported";
    }

    if (state.errorTime != 0) {
        const QString errorTime =
                QDateTime::fromMSecsSinceEpoch(state.errorTime).toString("yyyy-MM-dd hh:mm:ss");

        line += QString("; %1: %2 %3")
                        .arg(state.failed ? "failed" : "last error", errorTime, state.errorMessage);
    }

    return line;
}

void appendProxyStates(QStringList &lines, const ProxyRelayStatus &status)
{
    for (const ProxyRelayProxyState &state : status.proxyStates) {
        lines.append(proxyStateLine(state));
    }
}

void appendRelayStatus(QStringList &lines, const ProxyRelayStatus &status)
{
    const QString notListening = notListeningText(status);
    if (!notListening.isEmpty()) {
        lines.append("not listening: " + notListening);
    }

    if (status.unresolvedMask != 0) {
        const QVariant proxyIds = ControlCommandUtil::maskIds(status.unresolvedMask);
        lines.append("unresolved proxies: " + proxyIds.toStringList().join(", "));
    }

    appendProxyStates(lines, status);

    if (!status.errorMessage.isEmpty()) {
        lines.append(status.errorMessage);
    }
}

bool reportStatus(ProcessCommandResult &r)
{
    auto proxyManager = Fort::proxyManager();
    if (!proxyManager) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "The Proxy relay isn't supported on Windows 7");
    }

    const ProxyRelayStatus &status = proxyManager->status();
    const ProxyRelayStatus::State state = status.state();

    ControlCommandUtil::setReportResult(
            r, state, relayStateNames[state], relayStatusDetails(status));

    if (!r.isJson) {
        QStringList lines = { r.errorMessage };
        appendRelayStatus(lines, status);

        r.errorMessage = lines.join('\n');
    }

    return true;
}

bool processProxyAction(ProcessCommandResult &r, ProxyAction proxyAction, const QVariantList &args)
{
    switch (proxyAction) {
    case ProxyActionAdd:
        return addProxy(r, args);
    case ProxyActionDel:
        return deleteProxy(r, args);
    case ProxyActionGet:
        return getProxyFields(r, args);
    case ProxyActionDefault:
        return setDefaultProxy(r, args);
    case ProxyActionList:
        return listProxies(r);
    default:
        return reportStatus(r);
    }
}

}

ControlCommandHelp ControlCommandProxy::help() const
{
    return {
        .summary = "Manage the Proxies, report the relay's state",
        .usages = { "proxy list", "proxy report",
                "proxy add <proxy-name> <host> <port> [<key>=<value>...]", "proxy del|get <proxy>",
                "proxy default <proxy>|off [allPrograms=0|1]" },
        .notes = { "<proxy>: its id or unique name",
                "<key>: type (socks5|http), userName, password, proxyLocals, filterLocalhost, "
                "proxyIPv6, proxyUdp, proxyDns, acceptZones, rejectZones (<zone>,...), "
                "notes" },
    };
}

bool ControlCommandProxy::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const ProxyAction proxyAction = proxyActionByText(args.value(0).toString());

    if (proxyAction == ProxyActionInvalid || args.size() < proxyActionArgsCount(proxyAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandProxy::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ProxyAction proxyAction = proxyActionByText(p.args.value(0).toString());

    return processProxyAction(r, proxyAction, p.args);
}

bool ControlCommandProxy::isReadOnly(const QVariantList &args) const
{
    switch (proxyActionByText(args.value(0).toString())) {
    case ProxyActionGet:
    case ProxyActionReport:
    case ProxyActionList:
        return true;
    default:
        return false;
    }
}
