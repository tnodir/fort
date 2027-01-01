#include "controlcommandaddr.h"

#include <functional>

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <util/apptranslator.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum AddrAction : qint8 {
    AddrActionInvalid = -1,
    AddrActionSetText = 0,
    AddrActionGetText,
    AddrActionSetZones,
    AddrActionGetZones,
};

QStringList addrActionNames()
{
    // Sync with enum AddrAction
    return { "set-text", "get-text", "set-zones", "get-zones" };
}

QStringList addressListNames()
{
    // Sync with enum FirewallConf::AddressList, from AddressListLan
    return { "local-net", "allow-inet", "block-inet" };
}

AddrAction addrActionByText(const QString &commandText)
{
    return AddrAction(addrActionNames().indexOf(commandText));
}

int addrActionArgsCount(AddrAction addrAction)
{
    // The text actions have the <file-path> argument
    return (addrAction <= AddrActionGetText) ? 3 : 2;
}

AddrAction clientAddrAction(const QVariantList &args)
{
    const AddrAction addrAction = addrActionByText(args.value(0).toString());

    // The running instance reports the invalid arguments
    return (args.size() >= addrActionArgsCount(addrAction)) ? addrAction : AddrActionInvalid;
}

bool validateConf(ProcessCommandResult &r, const FirewallConf &conf)
{
    const AppTranslator::SourceTextScope sourceTextScope;

    auto confManager = Fort::confManager();

    if (!confManager->validateConf(conf)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, confManager->errorMessage());
    }

    return true;
}

// Save the conf's copy changed by the function
bool saveConfCopy(
        ProcessCommandResult &r, const std::function<void(FirewallConf &conf)> &changeConf)
{
    auto confManager = Fort::confManager();

    FirewallConf conf;
    conf.copy(confManager->conf());

    changeConf(conf);
    conf.setOptEdited();

    if (!validateConf(r, conf))
        return false;

    return ControlCommandUtil::checkActionResult(
            r, confManager->save(conf, ini()), "Cannot save the addresses");
}

bool setAddressListText(
        ProcessCommandResult &r, FirewallConf::AddressList list, const QString &text)
{
    return saveConfCopy(r, [&](FirewallConf &conf) { conf.setAddressListText(list, text); });
}

bool setAddressListZones(
        ProcessCommandResult &r, FirewallConf::AddressList list, const QString &zonesText)
{
    QString idsText = zonesText;
    if (!ControlObjectUtil::convertListToIds(ControlObjectUtil::ObjectZone, idsText, r))
        return false;

    QVariant zoneIds;
    if (!ControlCommandUtil::parseIds(idsText, zoneIds)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid zone ids: " + zonesText);
    }

    const quint32 zonesMask = ControlCommandUtil::idsMask(zoneIds);

    return saveConfCopy(r, [&](FirewallConf &conf) { conf.setAddressListZones(list, zonesMask); });
}

bool reportAddressListZones(ProcessCommandResult &r, quint32 zonesMask)
{
    const QVariant zoneIds = ControlCommandUtil::maskIds(zonesMask);

    return ControlCommandUtil::setTextResult(
            r, ControlCommandUtil::idsText(zoneIds), { { "zones", zoneIds } });
}

bool processCommandAddrAction(
        ProcessCommandResult &r, const QVariantList &args, AddrAction addrAction)
{
    const auto list = FirewallConf::AddressList(
            FirewallConf::AddressListLan + addressListNames().indexOf(args.value(1).toString()));

    const auto &conf = confManager()->conf();

    switch (addrAction) {
    case AddrActionSetText: {
        return setAddressListText(r, list, args.value(2).toString());
    }
    case AddrActionGetText: {
        // The client writes the text to the file
        r.errorMessage = conf.addressListText(list);
        return true;
    }
    case AddrActionSetZones: {
        return setAddressListZones(r, list, args.value(2).toString());
    }
    default: // Get Zones
        return reportAddressListZones(r, conf.addressListZones(list));
    }
}

}

ControlCommandHelp ControlCommandAddr::help() const
{
    return {
        .summary = "Read or change the global address lists",
        .usages = { "addr set-text|get-text <list> <file-path>",
                "addr set-zones <list> [<zone>,...]", "addr get-zones <list>" },
        .notes = { "<list>: local-net|allow-inet|block-inet", "<zone>: its id or unique name",
                "<file-path> of set-text: - is the standard input" },
    };
}

bool ControlCommandAddr::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const AddrAction addrAction = addrActionByText(args.value(0).toString());

    const bool isValidAction = (addrAction != AddrActionInvalid
            && addressListNames().contains(args.value(1).toString()));
    if (!isValidAction || args.size() < addrActionArgsCount(addrAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandAddr::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const AddrAction addrAction = addrActionByText(p.args.value(0).toString());

    return processCommandAddrAction(r, p.args, addrAction);
}

bool ControlCommandAddr::isReadOnly(const QVariantList &args) const
{
    const AddrAction addrAction = addrActionByText(args.value(0).toString());

    return addrAction == AddrActionGetText || addrAction == AddrActionGetZones;
}

ControlCommandBase::ClientFileArg ControlCommandAddr::clientFileArg(const QVariantList &args) const
{
    switch (clientAddrAction(args)) {
    case AddrActionSetText:
        return ClientFileRead;
    case AddrActionGetText:
        return ClientFileWrite;
    default:
        return ClientFileNone;
    }
}
