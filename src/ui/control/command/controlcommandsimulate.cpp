#include "controlcommandsimulate.h"

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confpublishermanager.h>
#include <conf/filtersimconn.h>
#include <fortglobal.h>
#include <util/bitutil.h>
#include <util/fileutil.h>
#include <util/net/dirrange.h>
#include <util/net/netutil.h>
#include <util/net/profilerange.h>
#include <util/variantutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

QStringList resultNames()
{
    // Sync with enum DriverCommon::ConnFilterResult
    return { "allowed", "blocked", "ask", "ignored" };
}

QStringList hostNameResultNames()
{
    // Sync with enum FilterSimConn::HostNameResult
    return { "none", "matched", "blocked", "noForwarder" };
}

QVariantMap defaultConnFields()
{
    // The Filter Simulator window's defaults
    return {
        { "inherit", QString() },
        { "publisher", QString() },
        { "fileChanged", QString() },
        { "fileUnverified", QString() },
        { "port", QVariant::fromValue(quint16(443)) },
        { "host", QString() },
        { "proto", QString("tcp") },
        { "dir", QString("out") },
        { "localIp", QString() },
        { "localPort", QVariant::fromValue(quint16(0)) },
        { "loopback", false },
        { "dnsForwarder", false },
        { "profile", QString("public") },
    };
}

bool fillConnAddresses(ProcessCommandResult &r, FilterSimConn &simConn, const QString &remoteIpText,
        const QVariantMap &fields)
{
    if (!simConn.setRemoteIp(remoteIpText, fields["loopback"].toBool())) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid <remote-ip>: " + remoteIpText);
    }

    const QString hostNameText = fields["host"].toString();

    if (!simConn.setHostName(hostNameText)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("host", hostNameText));
    }

    const QString localIpText = fields["localIp"].toString();

    if (!simConn.setLocalIp(localIpText)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("localIp", localIpText));
    }

    return true;
}

QString ambiguousPublisherText(const QVector<Publisher> &publishers)
{
    QStringList signers;
    for (const Publisher &publisher : publishers) {
        signers.append(publisher.signer);
    }

    return "Ambiguous publisher's name, use the signer:\n" + signers.join('\n');
}

// The publisher by its name or full signer; none - 0, empty - the file's
bool fillConnPublisher(ProcessCommandResult &r, FilterSimConn &simConn, const QString &text)
{
    if (text.isEmpty())
        return true;

    if (text == "none") {
        simConn.publisherId = 0;
        return true;
    }

    const auto publishers = confPublisherManager()->publishersByText(text);

    if (publishers.size() != 1) {
        return publishers.isEmpty()
                ? ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                          ControlCommandUtil::invalidValueText("publisher", text))
                : ControlCommandUtil::setErrorResult(
                          r, Control::ErrorAmbiguous, ambiguousPublisherText(publishers));
    }

    simConn.publisherId = publishers.constFirst().publisherId;

    return true;
}

// The boolean field; empty - nullopt
bool fillOptionalBool(ProcessCommandResult &r, const QVariantMap &fields, const QString &key,
        std::optional<bool> &value)
{
    const QString text = fields[key].toString();
    if (text.isEmpty())
        return true;

    QVariant v;
    if (!VariantUtil::parseBool(text, v)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, ControlCommandUtil::invalidValueText(key, text));
    }

    value = v.toBool();

    return true;
}

// The process's file's check given instead of the path's file's one; empty - the file's
bool fillConnFile(ProcessCommandResult &r, FilterSimConn &simConn, const QVariantMap &fields)
{
    return fillConnPublisher(r, simConn, fields["publisher"].toString())
            && fillOptionalBool(r, fields, "fileChanged", simConn.fileChanged)
            && fillOptionalBool(r, fields, "fileUnverified", simConn.fileUnverified);
}

// The field's id by its name, 0 - invalid
quint8 fieldIdByName(ProcessCommandResult &r, const QVariantMap &fields, const QString &key,
        quint8 (*idByName)(const QString &name))
{
    const QString text = fields[key].toString();
    const quint8 id = idByName(text);

    if (id == 0) {
        ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, ControlCommandUtil::invalidValueText(key, text));
    }

    return id;
}

bool fillConnProto(ProcessCommandResult &r, FORT_CONF_META_CONN &conn, const QVariantMap &fields)
{
    const QString protoText = fields["proto"].toString();

    bool ok;
    conn.ip_proto = NetUtil::protocolNumber(protoText, ok);

    if (!ok) {
        ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("proto", protoText));
    }

    return ok;
}

bool fillConnFields(ProcessCommandResult &r, FORT_CONF_META_CONN &conn, const QVariantMap &fields)
{
    const quint8 directionId = fieldIdByName(r, fields, "dir", &DirRange::directionIdByName);
    const quint8 profileId = fieldIdByName(r, fields, "profile", &ProfileRange::profileIdByName);

    if (directionId == 0 || profileId == 0)
        return false;

    conn.inbound = (directionId == FORT_RULE_FILTER_DIRECTION_IN);
    // The profile's filter bit: 1 << profile_id
    conn.profile_id = BitUtil::bitScanForward(profileId);
    conn.is_fort_service = fields["dnsForwarder"].toBool();
    conn.local_port = fields["localPort"].toUInt();
    conn.remote_port = fields["port"].toUInt();

    return fillConnProto(r, conn, fields);
}

bool fillSimConn(ProcessCommandResult &r, FilterSimConn &simConn, const QVariantList &args)
{
    QVariantMap fields = defaultConnFields();

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    simConn.appPath = args.value(0).toString().trimmed();
    simConn.inheritAppPath = fields["inherit"].toString().trimmed();

    return fillConnFile(r, simConn, fields)
            && fillConnAddresses(r, simConn, args.value(1).toString(), fields)
            && fillConnFields(r, simConn.conn, fields);
}

QVariantMap simConnFields(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;
    const FORT_APP_DATA &appData = conn.app.data;

    QVariantList subRuleIdsList;
    VariantUtil::vectorToList(simConn.subRuleIds(), subRuleIdsList);

    QVariantMap fields = {
        { "result", resultNames().value(simConn.result) },
        { "proxied", bool(conn.proxied) },
        { "proxy", int(conn.proxy_id) },
        { "hostName", hostNameResultNames().value(simConn.hostNameResult) },
        { "hostDependent", simConn.hostDependent },
        { "fileChecked", simConn.fileChecked },
        { "fileUnknown", bool(simConn.conn.file_unknown) },
        { "publisher", int(simConn.file.publisher_id) },
        { "fileChanged", bool(simConn.file.changed) },
        { "fileUnverified", bool(simConn.file.unverified) },
        { "terminated", bool(conn.act.terminated) },
        { "subRules", subRuleIdsList },
        { "app", appData.flags.found ? qint64(appData.app_id) : 0 },
    };

    fields.insert(ControlCommandUtil::reasonFields(conn.reason, conn.rule_id, conn.act.zone_id));

    return fields;
}

bool simulateConn(ProcessCommandResult &r, const QVariantList &args)
{
    FilterSimConn simConn;

    if (!fillSimConn(r, simConn, args))
        return false;

    if (!confManager()->simulateConn(simConn)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "Cannot simulate the connection");
    }

    return ControlCommandUtil::setObjectResult(r, simConnFields(simConn));
}

}

ControlCommandHelp ControlCommandSimulate::help() const
{
    return {
        .summary = "Show how a connection would be decided, without changes",
        .usages = { "simulate <app-path> <remote-ip> [<key>=<value>...]" },
        .notes = { "<key>: inherit=<program-path>, publisher=<name>|<signer>|none, "
                   "fileChanged=0|1, fileUnverified=0|1, port, host, proto=tcp|udp|icmp|<number>, "
                   "dir=out|in, localIp, localPort, loopback=0|1, dnsForwarder=0|1, "
                   "profile=public|private|domain" },
    };
}

bool ControlCommandSimulate::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.size() < 2) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandSimulate::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return simulateConn(r, p.args);
}

bool ControlCommandSimulate::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    ControlCommandUtil::convertClientAppPathArg(args, 0);

    static const QString inheritPrefix("inherit=");

    for (QVariant &arg : args) {
        const QString text = arg.toString();

        if (text.startsWith(inheritPrefix)) {
            const QString path = text.mid(inheritPrefix.size()).trimmed();
            arg = QString(inheritPrefix + FileUtil::networkPath(path));
        }
    }

    return ControlCommandBase::prepareClientArgs(args, r);
}
