#include "controlcommandconn.h"

#include <limits>

#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <model/appconnsearchmodel.h>
#include <util/net/countryrange.h>
#include <util/net/dirrange.h>
#include <util/net/netformatutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

inline constexpr int connsLimitDefault = 100;

QVariantMap connFields(const ConnRow &connRow)
{
    QVariantMap fields = {
        { "blocked", connRow.blocked },
        { "dropped", connRow.dropped },
        { "alerted", connRow.alerted },
        { "terminated", connRow.terminated },
        { "inherited", connRow.inherited },
        { "injected", connRow.injected },
        { "proxied", connRow.proxied },
        { "proxyRelay", connRow.proxyRelay },
        { "proxy", connRow.proxyId },
        { "dir", DirRange::directionName(connRow.inbound).toLower() },
        { "loopback", connRow.loopback },
        { "localNet", connRow.localNet },
        { "proto", int(connRow.ipProto) },
        { "local",
                NetFormatUtil::ipPortToAddressText(
                        connRow.localIp, connRow.localPort, connRow.isIPv6) },
        { "remote",
                NetFormatUtil::ipPortToAddressText(
                        connRow.remoteIp, connRow.remotePort, connRow.isIPv6) },
        { "host", connRow.remoteHost },
        { "country", CountryRange::codeText(connRow.country) },
        { "pid", connRow.pid },
        { "path", connRow.appPath },
        { "time", connRow.connTime.toSecsSinceEpoch() },
        { "id", connRow.connId },
    };

    fields.insert(ControlCommandUtil::reasonFields(connRow.reason, connRow.ruleId, connRow.zoneId));

    return fields;
}

bool listConns(ProcessCommandResult &r, const QVariantList &args)
{
    // Without "after": the last connections
    QVariantMap fields = {
        { "after", QVariant::fromValue(qint64(-1)) },
        { "limit", connsLimitDefault },
    };

    const bool hasAppPath =
            args.size() > 1 && !ControlCommandUtil::isFieldArg(args[1].toString(), fields);

    if (!ControlCommandUtil::parseFieldArgs(args, hasAppPath ? 2 : 1, fields, r))
        return false;

    const int limit = fields["limit"].toInt();
    if (limit <= 0) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("limit", QString::number(limit)));
    }

    const auto model = ControlCommandConn::createConnModel<ConnSearchModel, AppConnSearchModel>(
            hasAppPath ? args[1].toString().trimmed() : QString());

    const qint64 after = fields["after"].toLongLong();

    QVector<ConnRow> connRows;
    if (after >= 0) {
        model->loadConnRows(after, connRows, limit);
    } else {
        model->loadConnRowsBefore(std::numeric_limits<qint64>::max(), connRows, limit);
    }

    return ControlCommandConn::setConnsResult(r, connRows);
}

}

ControlCommandHelp ControlCommandConn::help() const
{
    return {
        .summary = "List the logged connections",
        .usages = { "conn list [<app-path>] [after=<conn-id>] [limit=<count>]" },
        .notes = { "after: list the connections after this id, else the last ones",
                "The ids start anew after clearing all connections, the later ones are shifted "
                "down after removing the found ones" },
    };
}

bool ControlCommandConn::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.value(0).toString() != "list") {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandConn::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return listConns(r, p.args);
}

bool ControlCommandConn::isReadOnly(const QVariantList & /*args*/) const
{
    return true;
}

bool ControlCommandConn::setConnsResult(ProcessCommandResult &r, const QVector<ConnRow> &connRows)
{
    QVariantList objects;

    for (const ConnRow &connRow : connRows) {
        objects.append(connFields(connRow));
    }

    return ControlCommandUtil::setListResult(r, /*ok=*/true, objects);
}

void ControlCommandConn::setModelApp(AppConnSearchModel &model, const QString &appPath)
{
    model.setApp(confAppManager()->appByPath(appPath));
}
