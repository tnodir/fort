#include "app.h"

#include <QVersionNumber>

#include <util/dateutil.h>
#include <util/net/actionrange.h>

namespace {

// An unparsable version is compared as a text
bool isVersionNotNewer(const QString &version, const QString &oldVersion)
{
    if (version == oldVersion)
        return true;

    const auto versionNumber = QVersionNumber::fromString(version);
    const auto oldVersionNumber = QVersionNumber::fromString(oldVersion);

    if (versionNumber.isNull() || oldVersionNumber.isNull())
        return false;

    return versionNumber <= oldVersionNumber;
}

}

bool AppFileSnapshot::isAccepted(const AppFileSnapshot &snapshot) const
{
    return hash == snapshot.hash || (!snapshot.prevHash.isEmpty() && hash == snapshot.prevHash);
}

bool AppFileSnapshot::isChanged(
        const AppFileSnapshot &snapshot, IniOptions::FileChangeAskMode askMode) const
{
    if (askMode == IniOptions::FileChangeAskNever || isAccepted(snapshot))
        return false;

    // The publisher changed or the signature is lost; an unsigned file's other content
    if (signer != snapshot.signer || signer.isEmpty())
        return true;

    // The same publisher's other content of the same or a lower version
    return askMode == IniOptions::FileChangeAskAny && isVersionNotNewer(version, snapshot.version);
}

bool AppFileSnapshot::isUpdate(const AppFileSnapshot &snapshot) const
{
    if (signer.isEmpty() || isAccepted(snapshot))
        return false;

    return signer == snapshot.signer && !isVersionNotNewer(version, snapshot.version);
}

AppFileSnapshot AppFileSnapshot::updatedBy(const AppFileSnapshot &file) const
{
    AppFileSnapshot snapshot = file;
    snapshot.acceptTime = acceptTime;
    snapshot.updateTime = DateUtil::now();
    snapshot.prevVersion = version;
    snapshot.prevHash = hash;

    return snapshot;
}

bool App::isFlagsEqual(const App &o) const
{
    return isBaseFlagsEqual(o) && isExtraFlagsEqual(o);
}

bool App::isBaseFlagsEqual(const App &o) const
{
    return isWildcard == o.isWildcard && applyParent == o.applyParent && applyChild == o.applyChild
            && applySpecChild == o.applySpecChild && killChild == o.killChild
            && blockInbound == o.blockInbound && blockOutbound == o.blockOutbound
            && lanOnly == o.lanOnly;
}

bool App::isExtraFlagsEqual(const App &o) const
{
    return parked == o.parked && logStat == o.logStat && logBlockedConn == o.logBlockedConn
            && logAllowedConn == o.logAllowedConn && blocked == o.blocked && ask == o.ask
            && killProcess == o.killProcess;
}

bool App::isZonesEqual(const App &o) const
{
    return zones.accept_mask == o.zones.accept_mask && zones.reject_mask == o.zones.reject_mask;
}

bool App::isSpeedLimitsEqual(const App &o) const
{
    return inLimitEnabled == o.inLimitEnabled && outLimitEnabled == o.outLimitEnabled
            && speedLimits.in_limit_id == o.speedLimits.in_limit_id
            && speedLimits.out_limit_id == o.speedLimits.out_limit_id;
}

bool App::isLinksEqual(const App &o) const
{
    return isZonesEqual(o) && isSpeedLimitsEqual(o) && proxyId == o.proxyId && groups == o.groups
            && ruleSet == o.ruleSet;
}

bool App::isFileEqual(const App &o) const
{
    return appOriginPath == o.appOriginPath && appPath == o.appPath && iconPath == o.iconPath
            && publisherId == o.publisherId && checkFileChanges == o.checkFileChanges
            && fileSnapshot == o.fileSnapshot;
}

bool App::isScheduleEqual(const App &o) const
{
    return scheduleAction == o.scheduleAction && scheduleTime == o.scheduleTime;
}

bool App::isTextsEqual(const App &o) const
{
    return notes == o.notes && filtersText == o.filtersText;
}

bool App::isOptionsEqual(const App &o) const
{
    return isFlagsEqual(o) && isLinksEqual(o) && isTextsEqual(o) && isFileEqual(o)
            && isScheduleEqual(o);
}

bool App::isNameEqual(const App &o) const
{
    return appName == o.appName;
}

App::Action App::action() const
{
    if (killProcess)
        return ActionKillProcess;

    if (ask)
        return ActionAsk;

    return blocked ? ActionBlock : ActionAllow;
}

void App::setAction(Action action)
{
    blocked = isActionBlocked(action);
    ask = (action == ActionAsk);
    killProcess = (action == ActionKillProcess);
}

bool App::isActionBlocked(Action action)
{
    return action == ActionBlock || action == ActionKillProcess;
}

QStringList App::actionIconPaths()
{
    return {
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK),
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
        ":/icons/delete.png",
        ":/icons/scull.png",
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK),
    };
}

bool App::isProcWild() const
{
    return applyParent || applyChild || killChild || killProcess;
}

bool App::hasFileChecks(IniOptions::FileChangeAskMode askMode) const
{
    return publisherId != 0 || hasSnapshotCheck(askMode);
}

// A mask's file without a snapshot is checked too: its first one is taken (TOFU).
// A mask's publisher vouches for its files.
bool App::hasSnapshotCheck(IniOptions::FileChangeAskMode askMode) const
{
    if (askMode == IniOptions::FileChangeAskNever || !checkFileChanges)
        return false;

    return isWildcard ? (publisherId == 0) : !fileSnapshot.isEmpty();
}

bool App::hasGroup() const
{
    return groups != 0;
}

bool App::hasZone() const
{
    return zones.accept_mask != 0 || zones.reject_mask != 0;
}

bool App::hasFilters() const
{
    return !filtersText.isEmpty();
}

bool App::hasSpeedLimit() const
{
    const FORT_SPEED_LIMIT_IDS limits = activeSpeedLimits();

    return limits.in_limit_id != 0 || limits.out_limit_id != 0;
}

bool App::hasProxy() const
{
    return proxyId != 0;
}

bool App::hasDefaultProxy() const
{
    return proxyId == ProxyIdDefault;
}

bool App::hasRule() const
{
    return !ruleSet.isEmpty();
}

FORT_SPEED_LIMIT_IDS App::activeSpeedLimits() const
{
    return {
        .in_limit_id = quint8(inLimitEnabled ? speedLimits.in_limit_id : 0),
        .out_limit_id = quint8(outLimitEnabled ? speedLimits.out_limit_id : 0),
    };
}

quint8 App::activeProxyId(quint8 defaultProxyId) const
{
    return hasDefaultProxy() ? defaultProxyId : proxyId;
}
