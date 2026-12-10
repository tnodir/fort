#ifndef FILTERSIMCONN_H
#define FILTERSIMCONN_H

#include <QString>

#include <optional>

#include <driver/drivercommon.h>

#include "rule.h"

class Conn;

struct FilterSimConn
{
    enum HostNameResult : qint8 {
        HostNameNone = 0, // no host name: see hostDependent
        HostNameMatched, // the IP is of the DNS Forwarder's match of the name
        HostNameBlocked, // a Block Zone lists the name: the DNS Forwarder doesn't resolve it
        HostNameNoForwarder, // the DNS Forwarder doesn't receive the system's queries
    };

    // Set the input by a collected connection
    void setConn(const Conn &v);

    // Set the remote address by its text; loopback for a loopback address too
    bool setRemoteIp(const QString &text, bool isLoopback = false);

    // Set the local address by its text of the remote address's IP version; empty for any
    bool setLocalIp(const QString &text);

    // Set the host name, which the program resolved to the remote IP, by its text; empty for none
    bool setHostName(const QString &text);

    // The filtered sub-rules' ids of the rule_id's one: down to the deepest
    RuleSetList subRuleIds() const;
    void setSubRuleIds(const RuleSetList &v);

    DriverCommon::ConnFilterResult result = DriverCommon::ConnFilterAllowed;
    HostNameResult hostNameResult = HostNameNone;

    // The result may change by the remote IP's names, which the driver's addresses of the host()
    // filters' and the Hosts Zones' names include, unknown here
    bool hostDependent = false;

    // The Program's search needed the process's file's check: see file
    bool fileChecked = false;

    // The process's file's check given instead of the path's file's one; nullopt - the file's
    std::optional<bool> fileChanged;
    std::optional<bool> fileUnverified;
    std::optional<quint16> publisherId; // 0 - none

    // The process's file's check by the Service, the given values applied
    FORT_APP_FILE file {};

    // The path's Program or the publisher's mask, which the file's check rejected; 0 - none
    quint32 rejectedAppId = 0;

    // The input: direction, IP version, profile, loopback, the Service's, protocol, addresses and
    // ports.
    // The results: reason, rule_id, sub_rule_ids, act.zone_id (of the Block Zone too) and app.data.
    FORT_CONF_META_CONN conn {};

    QString appPath; // the process's path, matched by the path() filters
    QString inheritAppPath; // the path of the Program whose rules it inherits ("Rules inheritance")
    QString hostName;
};

#endif // FILTERSIMCONN_H
