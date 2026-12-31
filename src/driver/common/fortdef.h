#ifndef FORTDEF_H
#define FORTDEF_H

enum FortLogType {
    FORT_LOG_TYPE_NONE = 0,
    FORT_LOG_TYPE_APP,
    FORT_LOG_TYPE_CONN,
    FORT_LOG_TYPE_PROMPT,
    FORT_LOG_TYPE_PROC_NEW,
    FORT_LOG_TYPE_STAT_TRAF,
    FORT_LOG_TYPE_TIME,
    FORT_LOG_TYPE_PROC_KILL,
    FORT_LOG_TYPE_FLOW_TRAF,
    FORT_LOG_TYPE_FLOW_CLOSED,
    FORT_LOG_TYPE_PROC_START,
    FORT_LOG_TYPE_PROC_EXIT,
    FORT_LOG_TYPE_PROC_SIGN,
    FORT_LOG_TYPE_PENDING_DECIDED,
    FORT_LOG_TYPE_COUNT,
};

enum FortLogConnFlag {
    FORT_LOG_CONN_IP6 = (1 << 0),
    FORT_LOG_CONN_INBOUND = (1 << 1),
    FORT_LOG_CONN_LOOPBACK = (1 << 2),
    FORT_LOG_CONN_INHERITED = (1 << 3),
    FORT_LOG_CONN_INJECTED = (1 << 4), /* the System's packet injected by the process */
    FORT_LOG_CONN_ALERTED = (1 << 5), /* by the Rule's Alert action */
    FORT_LOG_CONN_TERMINATED = (1 << 6),
    FORT_LOG_CONN_APP_ASKED = (1 << 7),
    FORT_LOG_CONN_PROC_PATH = (1 << 8), /* the paths are of the process's PROC_NEW */
    FORT_LOG_CONN_ACTIVITY = (1 << 9), /* for the Activity only, not for the connections' DB */
    FORT_LOG_CONN_FLOW_LOGGING = (1 << 10), /* the flow's bytes and FLOW_CLOSED follow */
    FORT_LOG_CONN_LOCAL_NET = (1 << 11), /* the remote address is of the LAN addresses */
    FORT_LOG_CONN_PROXIED = (1 << 12), /* to the proxy's relay: logged by its original remote */
    FORT_LOG_CONN_PROXY_RELAY = (1 << 13), /* the relay's connection to the proxy: likewise */
    FORT_LOG_CONN_APP_ALERTED = (1 << 14), /* the program itself is alerted */
};

enum FortConnReason {
    FORT_CONN_REASON_UNKNOWN = 0,
    FORT_CONN_REASON_IP_BLOCK_INET,
    FORT_CONN_REASON_REAUTH,
    FORT_CONN_REASON_PROGRAM,
    FORT_CONN_REASON_GROUP,
    FORT_CONN_REASON_FILTER_MODE,
    FORT_CONN_REASON_BLOCK_INET,
    FORT_CONN_REASON_ZONE,
    FORT_CONN_REASON_RULE,
    FORT_CONN_REASON_RULE_GLOB_PRE,
    FORT_CONN_REASON_RULE_GLOB_POST,
    FORT_CONN_REASON_ASK_LIMIT,
    FORT_CONN_REASON_BLOCK_INBOUND,
    FORT_CONN_REASON_PROGRAM_FILTER,
    FORT_CONN_REASON_BLOCK_OUTBOUND,
    FORT_CONN_REASON_ASK_PENDING,
    FORT_CONN_REASON_ASK_ALLOWED,
    FORT_CONN_REASON_ASK_BLOCKED,
    FORT_CONN_REASON_ASK_PROC_ALLOWED,
    FORT_CONN_REASON_IP_ALLOW_INET,
    FORT_CONN_REASON_DNS_FORWARDER,
    FORT_CONN_REASON_BLOCK_DNS,
    FORT_CONN_REASON_BLOCK_DOT,
    FORT_CONN_REASON_ASK_TIMEOUT, /* the pending connection is timed out */
    FORT_CONN_REASON_PROXY, /* the proxy's relay connects to the proxy for the program */
    FORT_CONN_REASON_PROXY_BLOCKED, /* the program's connection isn't redirected to its proxy */
    FORT_CONN_REASON_PROXY_RELAY_UNKNOWN, /* the relay's connection without its program */
    FORT_CONN_REASON_BIND_BLOCKED, /* the program's connection isn't bound to its interface */
    FORT_CONN_REASON_PROXY_REDIRECT_LOST, /* the relay would drop the proxied connection */
    FORT_CONN_REASON_DNS_FORWARDER_QUERY, /* the program asks the DNS Forwarder */
    FORT_CONN_REASON_BLOCK_LAN,
    FORT_CONN_REASON_APP_PUBLISHER_MISMATCH, /* the Program's file has another publisher */
    FORT_CONN_REASON_APP_FILE_CHANGED, /* the Program's file differs from its snapshot */
    FORT_CONN_REASON_APP_FILE_UNVERIFIED, /* the Program's file can't be verified */
    FORT_CONN_REASON_PUBLISHER_PENDING, /* paused till the process's file is checked */
    FORT_CONN_REASON_COUNT,
};

#endif // FORTDEF_H
