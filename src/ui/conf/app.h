#ifndef APP_H
#define APP_H

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <common/common_types.h>

#include <conf/defaultproxy.h>
#include <conf/rule.h>
#include <util/conf/connapp.h>

class App
{
public:
    // The special proxyId-s
    static constexpr quint8 ProxyIdUnset = 0; // the default Proxy, when it's of all Programs
    static constexpr quint8 ProxyIdNone = 0xFE; // always without a Proxy
    static constexpr quint8 ProxyIdDefault = 0xFF; // the conf's default Proxy

    enum Action : qint8 {
        ActionBlock = 0,
        ActionAllow,
        ActionRemove,
        ActionKillProcess,
        ActionAsk,
    };

    bool isFlagsEqual(const App &o) const;
    bool isBaseFlagsEqual(const App &o) const;
    bool isBlockFlagsEqual(const App &o) const;
    bool isExtraFlagsEqual(const App &o) const;
    bool isZonesEqual(const App &o) const;
    bool isSpeedLimitsEqual(const App &o) const;
    bool isLinksEqual(const App &o) const; // to the other conf objects
    bool isPathsEqual(const App &o) const;
    bool isScheduleEqual(const App &o) const;
    bool isTextsEqual(const App &o) const;
    bool isOptionsEqual(const App &o) const;
    bool isNameEqual(const App &o) const;

    bool isValid() const { return appId > 0; }

    /* The path to find the program's connections by: the wildcard's ones are found by its id */
    QString connFilterPath() const { return isWildcard ? QString() : appPath; }

    ConnApp connApp() const { return { .confAppId = appId, .appPath = connFilterPath() }; }

    // By the blocked, ask and killProcess flags: Allow, Block, Ask or Kill Process
    Action action() const;
    void setAction(Action action);

    static bool isActionBlocked(Action action);

    // By the Action
    static QStringList actionIconPaths();

    bool isProcWild() const;
    bool hasGroup() const;
    bool hasZone() const;
    bool hasFilters() const;
    bool hasSpeedLimit() const;
    bool hasBind() const;
    bool hasRule() const;

    FORT_SPEED_LIMIT_IDS activeSpeedLimits() const;
    bool hasProxy() const;
    bool hasDefaultProxy() const;
    quint8 activeProxyId(const DefaultProxy &defaultProxy) const;

public:
    bool isWildcard : 1 = false;
    bool applyParent : 1 = false;
    bool applyChild : 1 = false;
    bool applySpecChild : 1 = false;
    bool killChild : 1 = false;
    bool blockInbound : 1 = false;
    bool blockOutbound : 1 = false;
    bool blockInet : 1 = false;
    bool blockLan : 1 = false;
    bool parked : 1 = false;
    bool logStat : 1 = true;
    bool logAllowedConn : 1 = true;
    bool logBlockedConn : 1 = true;
    bool blocked : 1 = false;
    bool ask : 1 = false; // the not filtered connections ask the user, instead of allowed
    bool killProcess : 1 = false;
    bool alerted : 1 = false;
    bool inLimitEnabled : 1 = true;
    bool outLimitEnabled : 1 = true;

    qint8 scheduleAction : 4 = ActionBlock;

    quint8 proxyId = 0;
    quint8 bindId = 0;

    FORT_SPEED_LIMIT_IDS speedLimits = {};

    quint32 groups = 0;

    qint64 appId = 0;

    FORT_CONF_RULE_ZONES zones = {};

    QString appOriginPath;
    QString appPath;
    QString iconPath;
    QString appName;
    QString notes;
    QString filtersText;

    RuleSetList ruleSet;

    QDateTime scheduleTime;
    QDateTime creatTime;
};

#endif // APP_H
