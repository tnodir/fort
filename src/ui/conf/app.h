#ifndef APP_H
#define APP_H

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <common/common_types.h>

#include <conf/inioptions.h>
#include <conf/rule.h>
#include <util/conf/connapp.h>

// The Program's file as the user accepted it
struct AppFileSnapshot
{
    bool operator==(const AppFileSnapshot &o) const = default;

    bool isEmpty() const { return *this == AppFileSnapshot(); }

    // The file's change against the accepted snapshot, by the mode of asking again
    bool isChanged(const AppFileSnapshot &snapshot, IniOptions::FileChangeAskMode askMode) const;

    QString version;
    QString signer; // the signing certificate's subject: CN, O, C; empty - not signed validly
    QByteArray hash; // Authenticode digest
};

class App
{
public:
    enum Action : qint8 {
        ActionBlock = 0,
        ActionAllow,
        ActionRemove,
        ActionKillProcess,
        ActionAsk,
    };

    bool isFlagsEqual(const App &o) const;
    bool isBaseFlagsEqual(const App &o) const;
    bool isExtraFlagsEqual(const App &o) const;
    bool isZonesEqual(const App &o) const;
    bool isSpeedLimitsEqual(const App &o) const;
    bool isFileEqual(const App &o) const;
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
    bool hasFileChecks() const;
    bool hasSnapshotCheck() const;
    bool hasGroup() const;
    bool hasZone() const;
    bool hasFilters() const;
    bool hasSpeedLimit() const;
    bool hasRule() const;

    FORT_SPEED_LIMIT_IDS activeSpeedLimits() const;

public:
    bool isWildcard : 1 = false;
    bool applyParent : 1 = false;
    bool applyChild : 1 = false;
    bool applySpecChild : 1 = false;
    bool killChild : 1 = false;
    bool blockInbound : 1 = false;
    bool blockOutbound : 1 = false;
    bool lanOnly : 1 = false;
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
    bool checkFileChanges : 1 = true;

    qint8 scheduleAction : 4 = ActionBlock;

    FORT_SPEED_LIMIT_IDS speedLimits = {};

    quint16 publisherId = 0; // the file must be signed by the publisher, 0 - any file

    quint32 groups = 0;

    qint64 appId = 0;

    FORT_CONF_RULE_ZONES zones = {};

    QString appOriginPath;
    QString appPath;
    QString iconPath;
    QString appName;
    QString notes;
    QString filtersText;

    AppFileSnapshot fileSnapshot;

    RuleSetList ruleSet;

    QDateTime scheduleTime;
    QDateTime creatTime;
};

#endif // APP_H
