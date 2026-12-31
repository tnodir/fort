#ifndef APP_H
#define APP_H

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <common/common_types.h>

#include <conf/defaultproxy.h>
#include <conf/inioptions.h>
#include <conf/rule.h>
#include <util/conf/connapp.h>

// The Program's file as the user accepted it
struct AppFileSnapshot
{
    bool operator==(const AppFileSnapshot &o) const = default;

    bool isEmpty() const { return *this == AppFileSnapshot(); }

    // The file is read and its signature is checked: may be taken as a snapshot
    bool isVerified() const;

    // The file is the snapshot's one; not a file without the hash
    bool isAccepted(const AppFileSnapshot &snapshot) const;

    // The file's change against the accepted snapshot, by the mode of asking again
    bool isChanged(const AppFileSnapshot &snapshot, IniOptions::FileChangeAskMode askMode) const;

    // The same valid publisher's file of a higher version
    bool isUpdate(const AppFileSnapshot &snapshot) const;

    // The same valid publisher's file of a lower version
    bool isDowngrade(const AppFileSnapshot &snapshot) const;

    // The snapshot's file without a signer is found signed validly later
    bool isSignedLater(const AppFileSnapshot &snapshot) const;

    // The same signer of the same root
    bool isSamePublisher(const AppFileSnapshot &snapshot) const;

    // The update's file as the snapshot, keeping the acceptance and the replaced version
    AppFileSnapshot updatedBy(const AppFileSnapshot &file) const;

    // The snapshot with its file's signer found later
    AppFileSnapshot signedBy(const AppFileSnapshot &file) const;

    qint8 signStatus = 0; // AppInfo::SignStatus

    QDateTime acceptTime; // null - accepted on the save
    QDateTime updateTime; // of the same publisher's update; null - none

    QString version;
    QString prevVersion; // replaced by the update
    QString signer; // the signing certificate's subject: CN, O, C; empty - not signed validly
    QString signerRoot; // the SHA-1 thumbprint of the signer's chain's root: upper hex
    QString subject; // the signing certificate's full subject
    QByteArray hash; // Authenticode digest or the content's hash; empty - not calculated
};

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
    bool isFileEqual(const App &o) const;
    bool isScheduleEqual(const App &o) const;
    bool isTextsEqual(const App &o) const;
    bool isOptionsEqual(const App &o) const;
    bool isNameEqual(const App &o) const;

    bool isValid() const { return appId > 0; }

    /* The alert window is shown: the publisher's exact Program is only listed as new */
    bool isAlertAsked() const { return alerted && (isWildcard || !trustPublisher); }

    /* An exact path's Program has a publisher only while it's trusted, so asked by its action; a
     * mask requires its publisher in any action */
    bool canTrustPublisher() const { return publisherId != 0 && (isWildcard || ask); }
    void checkTrustPublisher();

    /* The user's action ends an exact path's trust: its file's changes are checked instead */
    void resetTrustPublisher();

    /* The path to find the program's connections by: the wildcard's ones are found by its id */
    QString connFilterPath() const { return isWildcard ? QString() : appPath; }

    /* The file of the fileSnapshot: none for a mask without the alerted one */
    const QString &snapshotFilePath() const { return isWildcard ? alertFilePath : appPath; }

    ConnApp connApp() const { return { .confAppId = appId, .appPath = connFilterPath() }; }

    /* The program has an id or a path to find its connections by */
    bool hasConnApp() const { return !connApp().isNull(); }

    // By the blocked, ask and killProcess flags: Allow, Block, Ask or Kill Process
    Action action() const;
    void setAction(Action action);

    static bool isActionBlocked(Action action);

    // By the Action
    static QStringList actionIconPaths();

    bool isProcWild() const;
    bool hasFileChecks(IniOptions::FileChangeAskMode askMode) const;
    bool hasSnapshotCheck(IniOptions::FileChangeAskMode askMode) const;
    bool hasGroup() const;
    bool hasZone() const;
    bool hasFilters() const;
    bool hasSpeedLimit() const;
    bool hasBind() const;
    bool hasRule() const;

    FORT_SPEED_LIMIT_IDS activeSpeedLimits() const;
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
    bool trustPublisher : 1 = false; // asked, unless its publisher is trusted
    bool publisherAllowed : 1 = false; // its publisher is trusted now: read only
    bool checkFileChanges : 1 = true;

    qint8 scheduleAction : 4 = ActionBlock;

    quint8 proxyId = 0;
    quint8 bindId = 0;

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

    QString alertFilePath; // the file which alerted the program: normalized
    AppFileSnapshot fileSnapshot; // the exact path's file's one, a mask's alerted file's one

    RuleSetList ruleSet;

    QDateTime scheduleTime;
    QDateTime creatTime;
};

#endif // APP_H
