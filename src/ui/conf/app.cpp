#include "app.h"

#include <util/net/actionrange.h>

bool AppFileSnapshot::isChanged(
        const AppFileSnapshot &snapshot, IniOptions::FileChangeAskMode askMode) const
{
    if (askMode == IniOptions::FileChangeAskNever || hash == snapshot.hash)
        return false;

    // The publisher changed or the signature is lost; an unsigned file's other content
    if (signer != snapshot.signer || signer.isEmpty())
        return true;

    // The same publisher's other content of the same version
    return askMode == IniOptions::FileChangeAskAny && version == snapshot.version;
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
    return isFlagsEqual(o) && isZonesEqual(o) && isSpeedLimitsEqual(o) && groups == o.groups
            && isTextsEqual(o) && ruleSet == o.ruleSet && isFileEqual(o) && isScheduleEqual(o);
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

bool App::hasFileChecks() const
{
    return publisherId != 0 || hasSnapshotCheck();
}

bool App::hasSnapshotCheck() const
{
    return checkFileChanges && !fileSnapshot.isEmpty();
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
