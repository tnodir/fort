#include "controlcommandzone.h"

#include <conf/confzonemanager.h>
#include <conf/zone.h>
#include <fortglobal.h>
#include <model/zonelistmodel.h>
#include <model/zonesourcewrapper.h>
#include <task/taskinfozonedownloader.h>
#include <task/taskmanager.h>
#include <util/json/jsonfilter.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum ZoneAction : qint8 {
    ZoneActionInvalid = -1,
    ZoneActionUpdate = 0,
    ZoneActionAdd,
    ZoneActionDel,
    ZoneActionGet,
    ZoneActionGetText,
    ZoneActionList,
};

QStringList zoneActionNames()
{
    // Sync with enum ZoneAction
    return { "update", "add", "del", "get", "get-text", "list" };
}

ZoneAction zoneActionByText(const QString &commandText)
{
    return ZoneAction(zoneActionNames().indexOf(commandText));
}

int zoneActionArgsCount(ZoneAction zoneAction)
{
    // The add and get-text actions have the <file-path> argument
    switch (zoneAction) {
    case ZoneActionAdd:
    case ZoneActionGetText:
        return 3;
    case ZoneActionDel:
    case ZoneActionGet:
        return 2;
    default:
        return 1;
    }
}

// The action with its arguments, else invalid
ZoneAction validZoneAction(const QVariantList &args)
{
    const ZoneAction zoneAction = zoneActionByText(args.value(0).toString());

    return (args.size() >= zoneActionArgsCount(zoneAction)) ? zoneAction : ZoneActionInvalid;
}

QVariantMap zoneFields(const Zone &zone)
{
    return {
        { "source", zone.sourceCode },
        { "enabled", zone.enabled },
        { "customUrl", zone.customUrl },
        { "url", zone.url },
        { "formData", zone.formData },
        { "jsonFilter", zone.jsonFilter },
    };
}

bool fillZoneSource(ProcessCommandResult &r, Zone &zone, const QString &sourceCode)
{
    const ZoneSourceWrapper zoneSource(zoneListModel()->zoneSourceByCode(sourceCode));

    if (zoneSource.code() != sourceCode) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("source", sourceCode));
    }

    zone.sourceCode = sourceCode;

    return true;
}

bool fillZoneJsonFilter(ProcessCommandResult &r, Zone &zone, const QString &jsonFilter)
{
    if (!JsonFilter().parse(jsonFilter)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("jsonFilter", jsonFilter));
    }

    zone.jsonFilter = jsonFilter;

    return true;
}

bool fillZoneFields(ProcessCommandResult &r, Zone &zone, const QVariantList &args, int index)
{
    QVariantMap fields = zoneFields(zone);

    if (!ControlCommandUtil::parseFieldArgs(args, index, fields, r))
        return false;

    if (!fillZoneSource(r, zone, fields["source"].toString()))
        return false;

    zone.enabled = fields["enabled"].toBool();
    zone.customUrl = fields["customUrl"].toBool();
    zone.url = fields["url"].toString();
    zone.formData = fields["formData"].toString();

    return fillZoneJsonFilter(r, zone, fields["jsonFilter"].toString());
}

bool addZone(ProcessCommandResult &r, const QVariantList &args)
{
    Zone zone;
    zone.zoneName = args.value(1).toString();
    zone.sourceCode = "text";
    zone.textInline = args.value(2).toString();

    if (zone.zoneName.isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "<zone-name> is empty");
    }

    if (!fillZoneFields(r, zone, args, 3))
        return false;

    if (!confZoneManager()->addOrUpdateZone(zone)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Cannot save the Zone");
    }

    return ControlCommandUtil::setIdResult(r, zone.zoneId);
}

qint64 timeSecs(const QDateTime &time)
{
    return time.isNull() ? 0 : time.toSecsSinceEpoch();
}

// The JSON has also the inline text and the download's results
QVariantMap zoneObject(const Zone &zone, bool isJson)
{
    QVariantMap fields = zoneFields(zone);
    fields.insert("name", zone.zoneName);
    fields.insert("id", zone.zoneId);

    if (!isJson)
        return fields;

    fields.insert("addressCount", zone.addressCount);
    fields.insert("lastRun", timeSecs(zone.lastRun));
    fields.insert("lastSuccess", timeSecs(zone.lastSuccess));

    if (taskManager()->taskInfoZoneDownloader()->isInlineZone(zone)) {
        fields.insert("text", zone.textInline);
    }

    return fields;
}

bool loadZoneByArg(ProcessCommandResult &r, Zone &zone, const QVariantList &args)
{
    return ControlObjectUtil::loadObject(
            ControlObjectUtil::ObjectZone, args.value(1).toString(),
            [&](int id) { return confZoneManager()->loadZoneById(zone, id); }, r);
}

bool getZoneFields(ProcessCommandResult &r, const QVariantList &args)
{
    Zone zone;

    if (!loadZoneByArg(r, zone, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    return ControlCommandUtil::setObjectResult(r, zoneObject(zone, r.isJson));
}

bool getZoneText(ProcessCommandResult &r, const QVariantList &args)
{
    Zone zone;

    if (!loadZoneByArg(r, zone, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    // The client writes the text to the file
    if (!taskManager()->taskInfoZoneDownloader()->loadZoneText(zone, r.errorMessage)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "The Zone's addresses aren't loaded");
    }

    return true;
}

bool listZones(ProcessCommandResult &r)
{
    return ControlCommandUtil::listObjects(
            r, [](const auto &func) { return confZoneManager()->walkZones(func); },
            [&](const Zone &zone) { return zoneObject(zone, r.isJson); });
}

bool deleteZone(ProcessCommandResult &r, const QVariantList &args)
{
    Zone zone;

    if (!loadZoneByArg(r, zone, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    return ControlCommandUtil::checkActionResult(
            r, confZoneManager()->deleteZone(zone.zoneId), "Cannot delete the Zone");
}

bool processCommandZoneAction(
        ProcessCommandResult &r, const QVariantList &args, ZoneAction zoneAction)
{
    switch (zoneAction) {
    case ZoneActionUpdate: {
        taskManager()->runTask(TaskInfo::ZoneDownloader);
        return true;
    }
    case ZoneActionAdd: {
        return addZone(r, args);
    }
    case ZoneActionGet: {
        return getZoneFields(r, args);
    }
    case ZoneActionGetText: {
        return getZoneText(r, args);
    }
    case ZoneActionList: {
        return listZones(r);
    }
    default: // Del
        return deleteZone(r, args);
    }
}

}

ControlCommandHelp ControlCommandZone::help() const
{
    return {
        .summary = "Manage the Zones: the address lists",
        .usages = { "zone list", "zone update",
                "zone add <zone-name> <file-path> [<key>=<value>...]", "zone del|get <zone>",
                "zone get-text <zone> <file-path>" },
        .notes = { "<zone>: its id or unique name", "<file-path> of add: - is the standard input",
                "<key>: source, enabled, customUrl, url, formData, jsonFilter" },
    };
}

bool ControlCommandZone::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const ZoneAction zoneAction = validZoneAction(args);

    if (zoneAction == ZoneActionInvalid) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandZone::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const ZoneAction zoneAction = validZoneAction(p.args);

    return processCommandZoneAction(r, p.args, zoneAction);
}

bool ControlCommandZone::isReadOnly(const QVariantList &args) const
{
    switch (zoneActionByText(args.value(0).toString())) {
    case ZoneActionGet:
    case ZoneActionGetText:
    case ZoneActionList:
        return true;
    default:
        return false;
    }
}

ControlCommandBase::ClientFileArg ControlCommandZone::clientFileArg(const QVariantList &args) const
{
    switch (validZoneAction(args)) {
    case ZoneActionAdd:
        return ClientFileRead;
    case ZoneActionGetText:
        return ClientFileWrite;
    default:
        return ClientFileNone;
    }
}
