#include "app.h"

#include <QVersionNumber>

#include <compare>

#include <appinfo/appinfo.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/net/actionrange.h>

namespace {

// An unparsable version is compared as a text: only an equal one is ordered
std::partial_ordering compareVersions(const QString &version, const QString &oldVersion)
{
    if (version == oldVersion) {
        return std::partial_ordering::equivalent;
    }

    const auto versionNumber = QVersionNumber::fromString(version);
    const auto oldVersionNumber = QVersionNumber::fromString(oldVersion);

    if (versionNumber.isNull() || oldVersionNumber.isNull()) {
        return std::partial_ordering::unordered;
    }

    return QVersionNumber::compare(versionNumber, oldVersionNumber) <=> 0;
}

}

bool AppFileSnapshot::isVerified() const
{
    return !hash.isEmpty() && signStatus != AppInfo::SignError;
}

bool AppFileSnapshot::isAccepted(const AppFileSnapshot &snapshot) const
{
    return !hash.isEmpty() && hash == snapshot.hash;
}

bool AppFileSnapshot::isChanged(
        const AppFileSnapshot &snapshot, IniOptions::FileChangeAskMode askMode) const
{
    if (askMode == IniOptions::FileChangeAskNever || isAccepted(snapshot))
        return false;

    // The publisher changed or the signature is lost; an unsigned file's other content
    if (!isSamePublisher(snapshot) || signer.isEmpty())
        return true;

    const auto order = compareVersions(version, snapshot.version);

    // The same publisher's lower version, or other content of the same one
    return order < 0 || (askMode == IniOptions::FileChangeAskAny && order == 0);
}

bool AppFileSnapshot::isUpdate(const AppFileSnapshot &snapshot) const
{
    if (hash.isEmpty() || signer.isEmpty())
        return false;

    if (isAccepted(snapshot))
        return false;

    return isSamePublisher(snapshot) && !(compareVersions(version, snapshot.version) <= 0);
}

bool AppFileSnapshot::isDowngrade(const AppFileSnapshot &snapshot) const
{
    if (signer.isEmpty() || !isSamePublisher(snapshot))
        return false;

    return compareVersions(version, snapshot.version) < 0;
}

bool AppFileSnapshot::isSignedLater(const AppFileSnapshot &snapshot) const
{
    if (hash.isEmpty() || hash != snapshot.hash)
        return false;

    return !signer.isEmpty() && snapshot.signer.isEmpty();
}

bool AppFileSnapshot::isSamePublisher(const AppFileSnapshot &snapshot) const
{
    return signer == snapshot.signer && signerRoot == snapshot.signerRoot;
}

AppFileSnapshot AppFileSnapshot::updatedBy(const AppFileSnapshot &file) const
{
    AppFileSnapshot snapshot = file;
    snapshot.acceptTime = acceptTime;
    snapshot.updateTime = DateUtil::now();
    snapshot.prevVersion = version;

    return snapshot;
}

AppFileSnapshot AppFileSnapshot::signedBy(const AppFileSnapshot &file) const
{
    AppFileSnapshot snapshot = *this;
    snapshot.signStatus = file.signStatus;
    snapshot.signer = file.signer;
    snapshot.signerRoot = file.signerRoot;
    snapshot.subject = file.subject;

    return snapshot;
}

bool App::isFlagsEqual(const App &o) const
{
    return isBaseFlagsEqual(o) && isBlockFlagsEqual(o) && isExtraFlagsEqual(o);
}

bool App::isBaseFlagsEqual(const App &o) const
{
    return isWildcard == o.isWildcard && applyParent == o.applyParent && applyChild == o.applyChild
            && applySpecChild == o.applySpecChild && killChild == o.killChild;
}

bool App::isBlockFlagsEqual(const App &o) const
{
    return blockInbound == o.blockInbound && blockOutbound == o.blockOutbound
            && blockInet == o.blockInet && blockLan == o.blockLan;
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
    return isZonesEqual(o) && isSpeedLimitsEqual(o) && proxyId == o.proxyId && bindId == o.bindId
            && groups == o.groups && ruleSet == o.ruleSet;
}

bool App::isFileEqual(const App &o) const
{
    return appOriginPath == o.appOriginPath && appPath == o.appPath && iconPath == o.iconPath
            && publisherId == o.publisherId && trustPublisher == o.trustPublisher
            && checkFileChanges == o.checkFileChanges && fileSnapshot == o.fileSnapshot;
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

void App::checkTrustPublisher()
{
    trustPublisher = trustPublisher && canTrustPublisher();

    if (!trustPublisher && !isWildcard) {
        publisherId = 0;
    }
}

void App::resetTrustPublisher()
{
    if (isWildcard || !trustPublisher)
        return;

    trustPublisher = false;
    checkFileChanges = true;
    publisherId = 0;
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
// A mask's publisher vouches for its files. A service's name has no file of its own.
bool App::hasSnapshotCheck(IniOptions::FileChangeAskMode askMode) const
{
    if (askMode == IniOptions::FileChangeAskNever || !checkFileChanges)
        return false;

    if (isWildcard) {
        return publisherId == 0;
    }

    return !fileSnapshot.isEmpty() && FileUtil::isAppFile(appPath);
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
    return blockInbound || blockOutbound || blockInet || blockLan || !filtersText.isEmpty();
}

bool App::hasSpeedLimit() const
{
    const FORT_SPEED_LIMIT_IDS limits = activeSpeedLimits();

    return limits.in_limit_id != 0 || limits.out_limit_id != 0;
}

bool App::hasBind() const
{
    return bindId != 0;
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

quint8 App::activeProxyId(const DefaultProxy &defaultProxy) const
{
    switch (proxyId) {
    case ProxyIdUnset:
        return defaultProxy.unsetProxyId();
    case ProxyIdNone:
        return 0;
    case ProxyIdDefault:
        return defaultProxy.proxyId;
    default:
        return proxyId;
    }
}
