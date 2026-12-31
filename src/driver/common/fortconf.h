#ifndef FORTCONF_H
#define FORTCONF_H

#include "common.h"

#define FORT_CONF_PROTO_MAX             255
#define FORT_CONF_PROTO_ARR_SIZE(n)     ((n) * sizeof(UINT8))
#define FORT_CONF_PROTO_RANGE_SIZE(n)   (FORT_CONF_PROTO_ARR_SIZE(n) * 2)
#define FORT_CONF_PORT_MAX              255
#define FORT_CONF_PORT_ARR_SIZE(n)      ((n) * sizeof(UINT16))
#define FORT_CONF_PORT_RANGE_SIZE(n)    (FORT_CONF_PORT_ARR_SIZE(n) * 2)
#define FORT_CONF_IP_MAX                (2 * 1024 * 1024)
#define FORT_CONF_IP4_ARR_SIZE(n)       ((n) * sizeof(UINT32))
#define FORT_CONF_IP6_ARR_SIZE(n)       ((n) * sizeof(ip6_addr_t))
#define FORT_CONF_IP4_RANGE_SIZE(n)     (FORT_CONF_IP4_ARR_SIZE(n) * 2)
#define FORT_CONF_IP6_RANGE_SIZE(n)     (FORT_CONF_IP6_ARR_SIZE(n) * 2)
#define FORT_CONF_RULE_MAX              1024
#define FORT_CONF_RULE_ID_MAX           (FORT_CONF_RULE_MAX + 2) /* with 2 Global rules */
#define FORT_CONF_RULE_GLOBAL_MAX       64
#define FORT_CONF_RULE_SET_MAX          32
#define FORT_CONF_RULE_FILTER_DEPTH_MAX 7
#define FORT_CONF_RULE_SET_DEPTH_MAX    8
#define FORT_CONF_SUB_RULE_IDS_MAX      FORT_CONF_RULE_SET_DEPTH_MAX
#define FORT_CONF_ZONE_MAX              32
#define FORT_CONF_GROUP_MAX             32
#define FORT_CONF_SPEED_LIMIT_MAX       32
#define FORT_CONF_PROXY_MAX             32
#define FORT_CONF_BIND_MAX              32
#define FORT_CONF_PERIOD_MAX            64
#define FORT_CONF_APPS_LEN_MAX          (64 * 1024 * 1024)
#define FORT_CONF_APP_PATH_MAX          (2 * 1024)
#define FORT_CONF_APP_PATH_MAX_SIZE     (FORT_CONF_APP_PATH_MAX * sizeof(WCHAR))
#define FORT_CONF_STR_ALIGN             4
#define FORT_CONF_STR_HEADER_SIZE(n)    (((n) + 1) * sizeof(UINT32))
#define FORT_CONF_STR_DATA_SIZE(size)   FORT_ALIGN_SIZE((size), FORT_CONF_STR_ALIGN)

#define FORT_SVCHOST_PREFIX L"\\svchost\\"
#define FORT_SVCHOST_PREFIX_SIZE                                                                   \
    (sizeof(FORT_SVCHOST_PREFIX) - sizeof(WCHAR)) /* skip terminating zero */

typedef struct fort_conf_flags
{
    union {
        UINT32 v;

        struct
        {
            UINT32 boot_filter : 1;
            UINT32 stealth_mode : 1;
            UINT32 trace_events : 1;

            UINT32 filter_enabled : 1;
            UINT32 filter_locals : 1;
            UINT32 filter_local_net : 1;

            UINT32 block_traffic : 1;
            UINT32 block_lan_traffic : 1;
            UINT32 block_inet_traffic : 1;
            UINT32 block_dns_ports : 1;

            UINT32 allow_all_new : 1;
            UINT32 ask_to_connect : 1;
            UINT32 group_blocked : 1;
            UINT32 speed_limiter_enabled : 1;
            UINT32 dns_forwarder_enabled : 1;
            UINT32 proxy_enabled : 1;

            UINT32 app_block_all : 1;
            UINT32 app_allow_all : 1;

            UINT32 filter_mode : 3;

            UINT32 log_stat : 1;
            UINT32 log_stat_no_filter : 1;
            UINT32 log_stat_reinjected : 1;
            UINT32 log_app : 1;

            UINT32 log_allowed_conn : 1;
            UINT32 log_blocked_conn : 1;
            UINT32 log_alerted_conn : 1;
            UINT32 log_dns_queries : 1; /* to the DNS Forwarder */

            UINT32 reserved_flags : 3; /* not used */
        };
    };
} FORT_CONF_FLAGS, *PFORT_CONF_FLAGS;

typedef const FORT_CONF_FLAGS *PCFORT_CONF_FLAGS;

typedef struct fort_service_info
{
    UINT32 process_id;

    UINT16 name_len;
    WCHAR name[2];
} FORT_SERVICE_INFO, *PFORT_SERVICE_INFO;

typedef const FORT_SERVICE_INFO *PCFORT_SERVICE_INFO;

#define FORT_SERVICE_INFO_NAME_MAX      256
#define FORT_SERVICE_INFO_NAME_MAX_SIZE (FORT_SERVICE_INFO_NAME_MAX * sizeof(WCHAR))

#define FORT_SERVICE_INFO_NAME_OFF offsetof(FORT_SERVICE_INFO, name)
#define FORT_SERVICE_INFO_MAX_SIZE (FORT_SERVICE_INFO_NAME_OFF + FORT_SERVICE_INFO_NAME_MAX_SIZE)

typedef struct fort_service_info_list
{
    UINT16 services_n;

    FORT_SERVICE_INFO data[1];
} FORT_SERVICE_INFO_LIST, *PFORT_SERVICE_INFO_LIST;

typedef const FORT_SERVICE_INFO_LIST *PCFORT_SERVICE_INFO_LIST;

#define FORT_SERVICE_INFO_LIST_DATA_OFF offsetof(FORT_SERVICE_INFO_LIST, data)
#define FORT_SERVICE_INFO_LIST_MIN_SIZE                                                            \
    (FORT_SERVICE_INFO_LIST_DATA_OFF + FORT_SERVICE_INFO_MAX_SIZE)

typedef struct fort_conf_proto_list
{
    UINT8 proto_n;
    UINT8 pair_n;

    UINT8 proto[1];
} FORT_CONF_PROTO_LIST, *PFORT_CONF_PROTO_LIST;

typedef const FORT_CONF_PROTO_LIST *PCFORT_CONF_PROTO_LIST;

typedef struct fort_conf_port_list
{
    UINT8 port_n;
    UINT8 pair_n;

    UINT16 port[1];
} FORT_CONF_PORT_LIST, *PFORT_CONF_PORT_LIST;

typedef const FORT_CONF_PORT_LIST *PCFORT_CONF_PORT_LIST;

typedef struct fort_conf_addr_list
{
    UINT32 ip_n;
    UINT32 pair_n;

    UINT32 ip[1];
} FORT_CONF_ADDR_LIST, *PFORT_CONF_ADDR_LIST;

typedef const FORT_CONF_ADDR_LIST *PCFORT_CONF_ADDR_LIST;

typedef struct fort_conf_addr_group
{
    UINT32 include_all : 1;
    UINT32 exclude_all : 1;
    UINT32 include_is_empty : 1;
    UINT32 exclude_is_empty : 1;

    UINT32 include_zones;
    UINT32 exclude_zones;

    UINT32 exclude_off;

    char data[4];
} FORT_CONF_ADDR_GROUP, *PFORT_CONF_ADDR_GROUP;

typedef const FORT_CONF_ADDR_GROUP *PCFORT_CONF_ADDR_GROUP;

enum FORT_CONF_ADDR_GROUP_INDEX {
    FORT_CONF_ADDR_GROUP_LAN = 0,
    FORT_CONF_ADDR_GROUP_INET,
};

enum FORT_RULE_FILTER_TYPE {
    FORT_RULE_FILTER_TYPE_INVALID = -1,
    FORT_RULE_FILTER_TYPE_ADDRESS = 0,
    FORT_RULE_FILTER_TYPE_PORT,
    FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS,
    FORT_RULE_FILTER_TYPE_LOCAL_PORT,
    FORT_RULE_FILTER_TYPE_PROTOCOL,
    FORT_RULE_FILTER_TYPE_IP_VERSION,
    FORT_RULE_FILTER_TYPE_DIRECTION,
    FORT_RULE_FILTER_TYPE_ZONES,
    FORT_RULE_FILTER_TYPE_HOST,
    FORT_RULE_FILTER_TYPE_AREA,
    FORT_RULE_FILTER_TYPE_PROFILE,
    FORT_RULE_FILTER_TYPE_ACTION,
    FORT_RULE_FILTER_TYPE_OPTION,
    FORT_RULE_FILTER_TYPE_COUNTRY,
    FORT_RULE_FILTER_TYPE_PATH,
    // Complex types
    FORT_RULE_FILTER_TYPE_PORT_TCP,
    FORT_RULE_FILTER_TYPE_PORT_UDP,
    // List types
    FORT_RULE_FILTER_TYPE_LIST_OR,
    FORT_RULE_FILTER_TYPE_LIST_AND,
};

enum {
    // IP Version
    FORT_RULE_FILTER_IP_VERSION_4 = (1 << 0),
    FORT_RULE_FILTER_IP_VERSION_6 = (1 << 1),
    // Direction
    FORT_RULE_FILTER_DIRECTION_IN = (1 << 0),
    FORT_RULE_FILTER_DIRECTION_OUT = (1 << 1),
    // Zones
    FORT_RULE_FILTER_ZONES_ACCEPTED = (1 << 0),
    FORT_RULE_FILTER_ZONES_REJECTED = (1 << 1),
    // Area
    FORT_RULE_FILTER_AREA_LOCALHOST = (1 << 0),
    FORT_RULE_FILTER_AREA_LAN = (1 << 1),
    FORT_RULE_FILTER_AREA_INET = (1 << 2),
    // Profile (Sync with WPF Profile values)
    FORT_RULE_FILTER_PROFILE_PUBLIC = (1 << 1),
    FORT_RULE_FILTER_PROFILE_PRIVATE = (1 << 2),
    FORT_RULE_FILTER_PROFILE_DOMAIN = (1 << 3),
    // Action
    FORT_RULE_FILTER_ACTION_ALLOW = (1 << 0),
    FORT_RULE_FILTER_ACTION_BLOCK = (1 << 1),
    FORT_RULE_FILTER_ACTION_ASK = (1 << 2),
    FORT_RULE_FILTER_ACTION_DROP = (1 << 3),
    // Options
    // FORT_CONN_FILTER_RESULT_CONN_*
};

typedef struct fort_conf_rule_filter_flags
{
    UINT16 flags;
} FORT_CONF_RULE_FILTER_FLAGS, *PFORT_CONF_RULE_FILTER_FLAGS;

typedef const FORT_CONF_RULE_FILTER_FLAGS *PCFORT_CONF_RULE_FILTER_FLAGS;

typedef struct fort_conf_rule_filter
{
    UINT32 is_not : 1;
    UINT32 equal_values : 1;
    UINT32 is_empty : 1;
    UINT32 type : 5;
    UINT32 size : 24;
} FORT_CONF_RULE_FILTER, *PFORT_CONF_RULE_FILTER;

typedef const FORT_CONF_RULE_FILTER *PCFORT_CONF_RULE_FILTER;

#define FORT_CONF_RULE_FILTER_SIZE_MAX ((1u << 24) - 1)

/* The filters' data of UINT16s and WCHARs */
#define FORT_CONF_RULE_FILTER_ALIGN sizeof(UINT16)

typedef struct fort_conf_rule_filter_host
{
    UINT32 name_n;

    char name_ids[4]; /* the sorted ids of the names, whose IPs ADDHOSTIPS adds (UINT64) */
} FORT_CONF_RULE_FILTER_HOST, *PFORT_CONF_RULE_FILTER_HOST;

typedef const FORT_CONF_RULE_FILTER_HOST *PCFORT_CONF_RULE_FILTER_HOST;

typedef struct fort_conf_rule_filter_country
{
    UINT16 country_n;

    UINT16 codes[1]; /* sorted FORT_COUNTRY_CODE()s */
} FORT_CONF_RULE_FILTER_COUNTRY, *PFORT_CONF_RULE_FILTER_COUNTRY;

typedef const FORT_CONF_RULE_FILTER_COUNTRY *PCFORT_CONF_RULE_FILTER_COUNTRY;

enum FORT_RULE_FILTER_PATH_TYPE {
    FORT_RULE_FILTER_PATH_TYPE_EXACT = 0,
    FORT_RULE_FILTER_PATH_TYPE_PREFIX,
    FORT_RULE_FILTER_PATH_TYPE_WILD,
    FORT_RULE_FILTER_PATH_TYPE_COUNT,
};

#define FORT_RULE_FILTER_PATH_LEN_MAX ((1u << 14) - 1)

typedef struct fort_conf_rule_filter_path_entry
{
    UINT16 len : 14; /* chars without the terminating zero */
    UINT16 type : 2; /* FORT_RULE_FILTER_PATH_TYPE */

    WCHAR path[1]; /* with its terminating zero */
} FORT_CONF_RULE_FILTER_PATH_ENTRY, *PFORT_CONF_RULE_FILTER_PATH_ENTRY;

typedef const FORT_CONF_RULE_FILTER_PATH_ENTRY *PCFORT_CONF_RULE_FILTER_PATH_ENTRY;

typedef struct fort_conf_rule_filter_path
{
    UINT16 path_n;

    char entries[2]; /* FORT_CONF_RULE_FILTER_PATH_ENTRYs of the process's path */
} FORT_CONF_RULE_FILTER_PATH, *PFORT_CONF_RULE_FILTER_PATH;

typedef const FORT_CONF_RULE_FILTER_PATH *PCFORT_CONF_RULE_FILTER_PATH;

typedef struct fort_conf_rule
{
    UINT16 enabled : 1;
    UINT16 blocked : 1;
    UINT16 ask : 1; /* the blocking Rule asks the user to connect */
    UINT16 exclusive : 1;
    UINT16 inline_zones : 1;
    UINT16 terminate : 1;
    UINT16 term_blocked : 1;
    UINT16 term_drop : 1; /* the blocking Terminating Rule drops the connection */
    UINT16 term_ask : 1; /* the blocking Terminating Rule asks the user to connect */
    UINT16 term_alert : 1;
    UINT16 log_allowed_conn : 1;
    UINT16 log_blocked_conn : 1;

    UINT16 has_zones : 1;
    UINT16 has_filters : 1;
    UINT16 reserved : 2; /* not used */

    UCHAR period_id; /* the Time Period's id: the Rule is active in it, 0 - always */

    UCHAR set_count;
} FORT_CONF_RULE, *PFORT_CONF_RULE;

typedef const FORT_CONF_RULE *PCFORT_CONF_RULE;

typedef struct fort_conf_rules_glob
{
    UINT16 pre_rule_id;
    UINT16 post_rule_id;
} FORT_CONF_RULES_GLOB, *PFORT_CONF_RULES_GLOB;

typedef struct fort_conf_rules
{
    UINT16 max_rule_id;
    UINT16 reserved; /* not used: aligns the data */

    FORT_CONF_RULES_GLOB glob;

    char data[4];
} FORT_CONF_RULES, *PFORT_CONF_RULES;

typedef const FORT_CONF_RULES *PCFORT_CONF_RULES;

typedef struct fort_conf_rule_flag
{
    UINT16 rule_id;
    UCHAR enabled;
} FORT_CONF_RULE_FLAG, *PFORT_CONF_RULE_FLAG;

typedef const FORT_CONF_RULE_FLAG *PCFORT_CONF_RULE_FLAG;

#define FORT_CONF_RULES_DATA_OFF offsetof(FORT_CONF_RULES, data)

#define FORT_CONF_RULES_OFFSETS_SIZE(max_rule_id) ((max_rule_id) * sizeof(UINT32))

#define FORT_CONF_RULES_SET_INDEXES_SIZE(n) ((n) * sizeof(UINT16))

#define FORT_CONF_RULE_SET_INDEXES_OFFSET(rule)                                                    \
    (sizeof(FORT_CONF_RULE) + ((rule)->has_zones ? sizeof(FORT_CONF_RULE_ZONES) : 0))

#define FORT_CONF_RULE_SIZE(rule)                                                                  \
    (FORT_CONF_RULE_SET_INDEXES_OFFSET(rule) + FORT_CONF_RULES_SET_INDEXES_SIZE((rule)->set_count))

typedef struct fort_conf_zones
{
    UINT32 mask;
    UINT32 enabled_mask;

    UINT32 addr_off[FORT_CONF_ZONE_MAX];

    char data[4];
} FORT_CONF_ZONES, *PFORT_CONF_ZONES;

typedef const FORT_CONF_ZONES *PCFORT_CONF_ZONES;

typedef struct fort_conf_zone_flag
{
    UCHAR zone_id;
    UCHAR enabled;
} FORT_CONF_ZONE_FLAG, *PFORT_CONF_ZONE_FLAG;

typedef const FORT_CONF_ZONE_FLAG *PCFORT_CONF_ZONE_FLAG;

/* The IPs added to the Zones and host() filters at runtime, e.g. of the hosts' DNS answers */
typedef struct fort_conf_host_ips
{
    UINT16 name_n;
    UINT16 ip4_n;
    UINT16 ip6_n;

    UINT32 zones_mask;
    UINT32 ttl; /* seconds */

    char data[4]; /* the host() filters' names' ids, then the IPv4 addresses, then the IPv6 ones */
} FORT_CONF_HOST_IPS, *PFORT_CONF_HOST_IPS;

typedef const FORT_CONF_HOST_IPS *PCFORT_CONF_HOST_IPS;

typedef struct fort_conf_rules_rt
{
    UINT16 max_rule_id;

    FORT_CONF_RULES_GLOB glob;

    UINT64 active_periods_mask;

    const UINT32 *rule_offsets;
    const char *rules_data;

    PCFORT_CONF_ZONES zones;
} FORT_CONF_RULES_RT, *PFORT_CONF_RULES_RT;

typedef const FORT_CONF_RULES_RT *PCFORT_CONF_RULES_RT;

typedef struct fort_conf_groups
{
    UINT32 mask; /* configured Groups */

    /* Effectively active Groups: the UI folds the Group's active period into it. */
    UINT32 enabled_mask;

    UINT32 exclusive_mask;

    UINT16 rule_ids[FORT_CONF_GROUP_MAX]; /* by Group index, 0 - no Rule */
} FORT_CONF_GROUPS, *PFORT_CONF_GROUPS;

typedef const FORT_CONF_GROUPS *PCFORT_CONF_GROUPS;

typedef struct fort_conf_group_flags
{
    UINT32 enabled_mask; /* effectively active Groups */
} FORT_CONF_GROUP_FLAGS, *PFORT_CONF_GROUP_FLAGS;

typedef const FORT_CONF_GROUP_FLAGS *PCFORT_CONF_GROUP_FLAGS;

typedef struct fort_traf
{
    union {
        UINT64 v;

        struct
        {
            UINT32 in_bytes;
            UINT32 out_bytes;
        };
    };
} FORT_TRAF, *PFORT_TRAF;

typedef struct fort_flow_stat
{
    UINT64 flow_id;
    FORT_TRAF traf;
} FORT_FLOW_STAT, *PFORT_FLOW_STAT;

typedef const FORT_FLOW_STAT *PCFORT_FLOW_STAT;

typedef struct fort_app_flags
{
    UINT32 apply_parent : 1;
    UINT32 apply_child : 1;
    UINT32 apply_spec_child : 1;
    UINT32 kill_child : 1;
    UINT32 block_inbound : 1;
    UINT32 block_outbound : 1;
    UINT32 block_inet : 1;
    UINT32 block_lan : 1;

    UINT32 log_stat : 1;
    UINT32 log_allowed_conn : 1;
    UINT32 log_blocked_conn : 1;

    UINT32 blocked : 1;
    UINT32 ask : 1; /* the not filtered connections ask the user, instead of allowed */
    UINT32 kill_process : 1;

    UINT32 proxy_unset : 1; /* the proxy isn't selected: the Default one of all programs */

    UINT32 is_new : 1; /* can not replace an existing app data? */
    UINT32 found : 1; /* is app data not empty? */
    UINT32 publisher_mismatch : 1; /* is the found path's Program of another publisher? */
    UINT32 file_changed : 1; /* does the found path's file differ from its Program's snapshot? */
    UINT32 file_unverified : 1; /* can't the found path's Program's file be verified? */
    UINT32 alerted : 1;

    UINT32 has_wildcard_app : 1; /* is the path listed by a wildcard app? */
    UINT32 prefix : 1; /* is the publisher app's path a prefix, not a wildcard? */

    UINT32 check_file : 1; /* is the file compared with its snapshot (a mask's first one taken)? */
    UINT32 trust_publisher : 1; /* is the asked app allowed, while its publisher is trusted? */

    UINT32 reserved : 7; /* not used */
} FORT_APP_FLAGS, *PFORT_APP_FLAGS;

typedef struct fort_app_data
{
    FORT_APP_FLAGS flags;

    FORT_CONF_RULE_ZONES zones;

    FORT_SPEED_LIMIT_IDS speed_limits;

    UCHAR proxy_id; /* 0 - no Proxy */
    UCHAR bind_id; /* 0 - not bound to an Interface */
    UINT16 publisher_id; /* the files' publisher, 0 - any */

    UINT32 groups; /* Group ids bit mask, 0 - no Group */

    UINT32 app_id;
} FORT_APP_DATA, *PFORT_APP_DATA;

typedef const FORT_APP_DATA *PCFORT_APP_DATA;

typedef struct fort_app_entry
{
    FORT_APP_DATA app_data;

    /* The Program's rule: its Network Filters and Rules (the rule's set), without zones and
     * Time Period, after the path, 0 - none */
    UINT32 rule_size;

    UINT16 path_len;

    WCHAR path[2];
} FORT_APP_ENTRY, *PFORT_APP_ENTRY;

typedef const FORT_APP_ENTRY *PCFORT_APP_ENTRY;

#define FORT_CONF_APP_ENTRY_PATH_OFF offsetof(FORT_APP_ENTRY, path)
#define FORT_CONF_APP_ENTRY_RULE_OFF(path_len)                                                     \
    (FORT_CONF_APP_ENTRY_PATH_OFF + (path_len) + sizeof(WCHAR)) /* include terminating zero */
#define FORT_CONF_APP_ENTRY_SIZE(path_len, rule_size)                                              \
    (FORT_CONF_APP_ENTRY_RULE_OFF(path_len) + (rule_size))

#define fort_conf_app_entry_size(app_entry)                                                        \
    FORT_CONF_APP_ENTRY_SIZE((app_entry)->path_len, (app_entry)->rule_size)

#define fort_conf_app_entry_rule(app_entry)                                                        \
    ((app_entry)->rule_size == 0 ? NULL                                                            \
                                 : (PCFORT_CONF_RULE) ((PCCH) (app_entry)                          \
                                           + FORT_CONF_APP_ENTRY_RULE_OFF((app_entry)->path_len)))

typedef struct fort_conf_app_find_result
{
    FORT_APP_DATA data;

    PCFORT_CONF_RULE rule; /* the Program's Network Filters and Rules, NULL - none */
} FORT_CONF_APP_FIND_RESULT, *PFORT_CONF_APP_FIND_RESULT;

/* The process's file, as checked by the service */
typedef struct fort_app_file
{
    UCHAR changed : 1; /* does the file differ from its Program's snapshot? */
    UCHAR unverified : 1; /* can't the file be identified: open for writing, another file at the
                           * path or its check timed out */
    UCHAR untrusted : 1; /* do the trusted publishers not cover the file? */

    UINT16 publisher_id; /* the file's publisher, 0 - none */
} FORT_APP_FILE, *PFORT_APP_FILE;

typedef const FORT_APP_FILE *PCFORT_APP_FILE;

/* The process's image file's identity */
typedef struct fort_psfile
{
    UCHAR writable : 1; /* the file has user writable references, so it may differ from the image */

    UINT32 volume_serial;

    UINT64 file_id; /* 0, when unknown */

    INT64 usn;
} FORT_PSFILE, *PFORT_PSFILE;

typedef const FORT_PSFILE *PCFORT_PSFILE;

#define FORT_PATH_BUFFER_DATA_MIN      (128 + 32)
#define FORT_PATH_BUFFER_DATA_MIN_SIZE (FORT_PATH_BUFFER_DATA_MIN * sizeof(WCHAR))

typedef struct fort_path_buffer
{
    void *buffer;

    FORT_APP_PATH path;
    WCHAR data[FORT_PATH_BUFFER_DATA_MIN];
} FORT_PATH_BUFFER, *PFORT_PATH_BUFFER;

#define FORT_PATH_BUFFER_PATH_OFF offsetof(FORT_PATH_BUFFER, path)

typedef struct fort_conf_conn_actions
{
    UCHAR blocked : 1;
    UCHAR drop_blocked : 1;
    UCHAR permit_hard : 1;
    UCHAR ask : 1; /* the blocked connection asks the user */
    UCHAR conn_log : 1;
    UCHAR conn_nolog : 1;
    UCHAR conn_alert : 1;
    UCHAR terminated : 1; /* by the Terminating Rule */

    UCHAR zone_id;
} FORT_CONF_CONN_ACTIONS;

#define FORT_SYSTEM_PROCESS_ID 4

struct fort_conf_meta_conn;

/* Is the connection's remote IP added to a name of the host() filter */
typedef BOOL fort_conf_host_ip_included_func(
        void *ctx, const struct fort_conf_meta_conn *conn, PCFORT_CONF_RULE_FILTER_HOST host);

typedef struct fort_conf_meta_conn
{
    UINT16 app_data_filled : 1;

    UINT16 is_reauth : 1;
    UINT16 inbound : 1;
    UINT16 isIPv6 : 1; /* of the local and remote IPs */
    UINT16 flow_ip6 : 1; /* of the flow: its socket's IP version */
    UINT16 profile_id : 2;
    UINT16 is_loopback : 1;
    UINT16 is_broadcast : 1;
    UINT16 is_local_net : 1;
    UINT16 is_fort_service : 1; /* the device's client: Fort Firewall's Service */
    UINT16 inherited : 1;
    UINT16 sent_by_proc : 1; /* the System's packet sent by the process of process_id */
    UINT16 injected : 1; /* the System's packet injected by the process of process_id */
    UINT16 ignore : 1;
    UINT16 app_ignored : 1; /* of the Ignore mode's unknown App: not added to the Programs */
    UINT16 ask_to_connect : 1;
    UINT16 app_asked : 1; /* asked by the App's data, else by a Rule */
    UINT16 file_unknown : 1; /* the Program is found after the process's file check */
    UINT16 file_unverified : 1; /* the process's file is checked, but its publisher is unknown */
    UINT16 proc_logged : 1; /* the process's PROC_NEW is logged */
    UINT16 flow_logging : 1; /* the CONN logs the flow */
    UINT16 activity_only : 1; /* the CONN isn't logged by the flags, only for the Activity */
    UINT16 proxied : 1; /* the program's connection to the proxy's relay: by its original remote */
    UINT16 proxy_relay : 1; /* the relay's connection to the proxy: of the program of process_id */
    UINT16 relay_unknown : 1; /* the Service's proxy connection without its relay's program */
    UINT16 redirect_lost : 1; /* the program's connection to the relay, which will drop it */
    UINT16 relay_reauth : 1; /* the reauthorized relay's flow by its kept origin: not blocked */
    UINT16 loopback_app_decided : 1; /* the outbound loopback may be decided by its App */

    FORT_CONF_CONN_ACTIONS act;

    UCHAR zones_accept_filtered : 1;
    UCHAR zones_reject_filtered : 1;
    UCHAR zones_accepted : 1;
    UCHAR zones_rejected : 1;

    UCHAR reason;

    UCHAR ip_proto;

    UCHAR proxy_id; /* the proxied, lost or relay's connection's: of its origin; else of its App */

    UCHAR sub_rule_ids_count;

    UINT16 rule_id; /* the top filtered rule: of the Program's Rules, a Group's or Global one */

    UINT16 local_port;
    UINT16 remote_port;

    UINT16 country; /* the remote IP's country, 0 - no countries' table */

    UINT32 process_id;

    UINT32 host_zones_mask; /* the Zones of the remote IP added at runtime */

    UINT64 flow_id;

    ip_addr_t local_ip;
    ip_addr_t remote_ip;

    UINT16 sub_rule_ids[FORT_CONF_SUB_RULE_IDS_MAX]; /* the rule_id's filtered sub-rules */

    FORT_CONF_APP_FIND_RESULT app;

    FORT_APP_PATH path;
    FORT_APP_PATH real_path;

    FORT_PATH_BUFFER path_buf;

    PVOID ps_name; /* referenced process's name */
    PVOID image_name; /* referenced image's path of the process injecting the packet */

    fort_conf_host_ip_included_func *host_ip_included; /* NULL - no host() filters' IPs */
    void *host_ip_ctx; /* of host_ip_included */
} FORT_CONF_META_CONN, *PFORT_CONF_META_CONN;

typedef const FORT_CONF_META_CONN *PCFORT_CONF_META_CONN;

enum {
    FORT_CONN_FILTER_RESULT_FALSE = 0,
    FORT_CONN_FILTER_RESULT_TRUE = (1 << 0),
    FORT_CONN_FILTER_RESULT_RULE_FILTER_ACTION = (1 << 1),
    FORT_CONN_FILTER_RESULT_ACTION_BLOCK = (1 << 2),
    FORT_CONN_FILTER_RESULT_ACTION_DROP = (1 << 3),
    FORT_CONN_FILTER_RESULT_CONN_LOG = (1 << 4),
    FORT_CONN_FILTER_RESULT_CONN_NOLOG = (1 << 5),
    FORT_CONN_FILTER_RESULT_CONN_ALERT = (1 << 6),
    FORT_CONN_FILTER_RESULT_ACTION_ASK = (1 << 7),
};

typedef UINT16 FORT_CONN_FILTER_RESULT;

typedef struct fort_speed_limit
{
    UINT16 plr; /* packet loss rate in 1/100% (0-10000, i.e. 10% packet loss = 1000) */
    UINT32 latency_ms; /* latency in milliseconds */
    UINT32 buffer_bytes; /* size of packet buffer in bytes (150,000 is the dummynet's default) */
    UINT64 bps; /* bandwidth in bytes per second */
} FORT_SPEED_LIMIT, *PFORT_SPEED_LIMIT;

typedef const FORT_SPEED_LIMIT *PCFORT_SPEED_LIMIT;

typedef struct fort_conf_speed_limits
{
    UINT32 mask; /* configured Speed Limits */
    UINT32 enabled_mask;

    FORT_SPEED_LIMIT limits[FORT_CONF_SPEED_LIMIT_MAX]; /* by Speed Limit index */
} FORT_CONF_SPEED_LIMITS, *PFORT_CONF_SPEED_LIMITS;

typedef const FORT_CONF_SPEED_LIMITS *PCFORT_CONF_SPEED_LIMITS;

typedef struct fort_conf_speed_limit_flags
{
    UINT32 enabled_mask;
} FORT_CONF_SPEED_LIMIT_FLAGS, *PFORT_CONF_SPEED_LIMIT_FLAGS;

typedef const FORT_CONF_SPEED_LIMIT_FLAGS *PCFORT_CONF_SPEED_LIMIT_FLAGS;

typedef struct fort_speed_limit_status
{
    UINT64 queued_bytes; /* size of the packets waiting for the bandwidth */
    UINT64 dropped_count; /* packets dropped on the buffer's overflow */
    UINT64 lost_count; /* packets dropped by the packet loss rate */
} FORT_SPEED_LIMIT_STATUS, *PFORT_SPEED_LIMIT_STATUS;

typedef const FORT_SPEED_LIMIT_STATUS *PCFORT_SPEED_LIMIT_STATUS;

typedef struct fort_speed_limits_status
{
    UINT32 mask; /* Speed Limits with queues */

    FORT_SPEED_LIMIT_STATUS limits[FORT_CONF_SPEED_LIMIT_MAX]; /* by Speed Limit index */
} FORT_SPEED_LIMITS_STATUS, *PFORT_SPEED_LIMITS_STATUS;

typedef const FORT_SPEED_LIMITS_STATUS *PCFORT_SPEED_LIMITS_STATUS;

typedef struct fort_conf_relay_ports
{
    union {
        UINT64 v;

        struct
        {
            UINT16 tcp_port4; /* 0 - no relay: the proxied connections are blocked */
            UINT16 tcp_port6;
            UINT16 udp_port4;
            UINT16 udp_port6;
        };
    };
} FORT_CONF_RELAY_PORTS, *PFORT_CONF_RELAY_PORTS;

typedef struct fort_conf_proxies
{
    UCHAR unknown_app_proxy_id; /* of the programs without an App, 0 - no Proxy */

    FORT_CONF_RELAY_PORTS relay_ports;

    UINT32 locals_mask; /* Proxy ids bit mask: proxy the local addresses too */
    UINT32 loopback_mask; /* Proxy ids bit mask: filter the Apps' outbound loopback by the Apps */
    UINT32 ipv6_mask; /* Proxy ids bit mask: proxy IPv6 too */
    UINT32 udp_mask; /* Proxy ids bit mask: proxy UDP too */

    /* By Proxy id - 1: proxy only to the accepted Zones, not to the rejected ones */
    FORT_CONF_RULE_ZONES zones[FORT_CONF_PROXY_MAX];
} FORT_CONF_PROXIES, *PFORT_CONF_PROXIES;

typedef const FORT_CONF_PROXIES *PCFORT_CONF_PROXIES;

/* The Interfaces' local addresses by Bind id - 1: zero - the interface has no address, its Apps'
 * connections are blocked */
typedef struct fort_conf_binds
{
    UINT32 udp_mask; /* Bind ids bit mask: bind UDP too, else it's blocked */

    UINT32 ip4[FORT_CONF_BIND_MAX];
    ip6_addr_t ip6[FORT_CONF_BIND_MAX];
} FORT_CONF_BINDS, *PFORT_CONF_BINDS;

typedef const FORT_CONF_BINDS *PCFORT_CONF_BINDS;

/* The redirected connection's context for the relay (SIO_QUERY_WFP_CONNECTION_REDIRECT_CONTEXT) */
typedef struct fort_proxy_redirect_context
{
    UCHAR is_ipv6 : 1;

    UCHAR proxy_id;

    UINT16 remote_port; /* the original destination */

    UINT32 process_id;

    ip_addr_t remote_ip;
} FORT_PROXY_REDIRECT_CONTEXT, *PFORT_PROXY_REDIRECT_CONTEXT;

typedef const FORT_PROXY_REDIRECT_CONTEXT *PCFORT_PROXY_REDIRECT_CONTEXT;

typedef struct fort_conf
{
    FORT_CONF_FLAGS flags;

    UCHAR proc_wild : 1; /* check also wildcard paths on process creation */
    /* an App has a Proxy, the default one too, or the unknown Apps: check the redirects;
       stays set after the App's removal until the next whole conf's write */
    UCHAR proxy_apps : 1;
    UCHAR bind_apps : 1; /* an App has a Bind: likewise */
    UCHAR file_checks : 1; /* are the processes' files checked by publisher or snapshot? */

    UINT16 wild_apps_n;
    UINT16 prefix_apps_n;
    UINT16 publisher_apps_n;
    UINT16 exe_apps_n;

    UINT32 addr_groups_off;
    UINT32 dns_http3_addrs_off; /* the DNS Forwarder's HTTP/3 servers, the System's QUIC */

    UINT32 wild_apps_off;
    UINT32 prefix_apps_off;
    UINT32 publisher_apps_off; /* the wildcard and prefix apps of publishers */
    UINT32 exe_apps_off;

    FORT_CONF_PROXIES proxies;
    FORT_CONF_BINDS binds;

    char data[4];
} FORT_CONF, *PFORT_CONF;

typedef const FORT_CONF *PCFORT_CONF;

typedef struct fort_conf_version
{
    UINT16 driver_version;
} FORT_CONF_VERSION, *PFORT_CONF_VERSION;

typedef const FORT_CONF_VERSION *PCFORT_CONF_VERSION;

typedef struct fort_conf_periods
{
    UINT64 active_mask; /* active Time Periods by id - 1 */
} FORT_CONF_PERIODS, *PFORT_CONF_PERIODS;

typedef const FORT_CONF_PERIODS *PCFORT_CONF_PERIODS;

typedef struct fort_conf_io
{
    FORT_CONF_PERIODS periods;

    FORT_CONF conf;
} FORT_CONF_IO, *PFORT_CONF_IO;

typedef const FORT_CONF_IO *PCFORT_CONF_IO;

/* The process allowed by the user instead of Ask to Connect */
typedef struct fort_proc_allow
{
    UINT32 process_id;
    UINT32 seconds; /* 0 - till the process's exit */
} FORT_PROC_ALLOW, *PFORT_PROC_ALLOW;

typedef const FORT_PROC_ALLOW *PCFORT_PROC_ALLOW;

/* The process's proxy for its TCP connection to the remote: the DNS Forwarder's query by the
 * program's proxy */
typedef struct fort_proc_proxy
{
    UCHAR isIPv6 : 1;
    UCHAR is_loopback : 1;

    UCHAR proxy_id; /* the output: 0 - direct */

    UINT16 remote_port;

    UINT32 process_id;

    ip_addr_t remote_ip;
} FORT_PROC_PROXY, *PFORT_PROC_PROXY;

typedef const FORT_PROC_PROXY *PCFORT_PROC_PROXY;

typedef struct fort_proc_publisher
{
    FORT_APP_FILE app_file; /* the process's file, as checked by the service */

    UINT32 process_id;
    UINT32 app_id; /* the Program the file is checked for: of the process's PROC_SIGN */

    INT64 create_time; /* the process's one from its PROC_SIGN */
} FORT_PROC_PUBLISHER, *PFORT_PROC_PUBLISHER;

typedef const FORT_PROC_PUBLISHER *PCFORT_PROC_PUBLISHER;

typedef struct fort_conf_zones_conn_filtered_result
{
    UCHAR filtered : 1;
    UCHAR included : 1;

    UCHAR zone_id;
} FORT_CONF_ZONES_CONN_FILTERED_RESULT;

typedef struct fort_conf_zones_conn_filtered_opt
{
    const FORT_CONF_RULE_ZONES rule_zones;
    FORT_CONF_ZONES_CONN_FILTERED_RESULT accept;
    FORT_CONF_ZONES_CONN_FILTERED_RESULT reject;
} FORT_CONF_ZONES_CONN_FILTERED_OPT, *PFORT_CONF_ZONES_CONN_FILTERED_OPT;

#define FORT_CONF_DATA_OFF          offsetof(FORT_CONF, data)
#define FORT_CONF_IO_CONF_OFF       offsetof(FORT_CONF_IO, conf)
#define FORT_CONF_PROTO_LIST_OFF    offsetof(FORT_CONF_PROTO_LIST, proto)
#define FORT_CONF_PORT_LIST_OFF     offsetof(FORT_CONF_PORT_LIST, port)
#define FORT_CONF_ADDR_LIST_OFF     offsetof(FORT_CONF_ADDR_LIST, ip)
#define FORT_CONF_ADDR_GROUP_OFF    offsetof(FORT_CONF_ADDR_GROUP, data)
#define FORT_CONF_ZONES_DATA_OFF    offsetof(FORT_CONF_ZONES, data)
#define FORT_CONF_HOST_IPS_DATA_OFF offsetof(FORT_CONF_HOST_IPS, data)

#define FORT_CONF_PROTO_LIST_SIZE(proto_n, pair_n)                                                 \
    (FORT_CONF_PROTO_LIST_OFF + FORT_CONF_PROTO_ARR_SIZE(proto_n)                                  \
            + FORT_CONF_PROTO_RANGE_SIZE(pair_n))

#define FORT_CONF_PORT_LIST_SIZE(port_n, pair_n)                                                   \
    (FORT_CONF_PORT_LIST_OFF + FORT_CONF_PORT_ARR_SIZE(port_n) + FORT_CONF_PORT_RANGE_SIZE(pair_n))

#define FORT_CONF_ADDR4_LIST_SIZE(ip_n, pair_n)                                                    \
    (FORT_CONF_ADDR_LIST_OFF + FORT_CONF_IP4_ARR_SIZE(ip_n) + FORT_CONF_IP4_RANGE_SIZE(pair_n))

#define FORT_CONF_ADDR6_LIST_SIZE(ip_n, pair_n)                                                    \
    (FORT_CONF_ADDR_LIST_OFF + FORT_CONF_IP6_ARR_SIZE(ip_n) + FORT_CONF_IP6_RANGE_SIZE(pair_n))

#define FORT_CONF_ADDR_LIST_SIZE(ip4_n, pair4_n, ip6_n, pair6_n)                                   \
    (FORT_CONF_ADDR4_LIST_SIZE(ip4_n, pair4_n) + FORT_CONF_ADDR6_LIST_SIZE(ip6_n, pair6_n))

#define FORT_CONF_HOST_NAME_IDS_SIZE(n) ((n) * sizeof(UINT64))

#define FORT_CONF_RULE_FILTER_HOST_OFF offsetof(FORT_CONF_RULE_FILTER_HOST, name_ids)

#define FORT_CONF_RULE_FILTER_HOST_SIZE(name_n)                                                    \
    (FORT_CONF_RULE_FILTER_HOST_OFF + FORT_CONF_HOST_NAME_IDS_SIZE(name_n))

#define FORT_CONF_RULE_FILTER_COUNTRY_OFF offsetof(FORT_CONF_RULE_FILTER_COUNTRY, codes)

#define FORT_CONF_RULE_FILTER_COUNTRY_SIZE(country_n)                                              \
    (FORT_CONF_RULE_FILTER_COUNTRY_OFF + (country_n) * sizeof(UINT16))

#define FORT_CONF_RULE_FILTER_PATH_OFF offsetof(FORT_CONF_RULE_FILTER_PATH, entries)

#define FORT_CONF_RULE_FILTER_PATH_SIZE(entries_size)                                              \
    (FORT_CONF_RULE_FILTER_PATH_OFF + (entries_size))

#define FORT_CONF_RULE_FILTER_PATH_ENTRY_OFF offsetof(FORT_CONF_RULE_FILTER_PATH_ENTRY, path)

#define FORT_CONF_RULE_FILTER_PATH_ENTRY_SIZE(len)                                                 \
    (FORT_CONF_RULE_FILTER_PATH_ENTRY_OFF + ((len) + 1) * sizeof(WCHAR)) /* with the zero */

#define FORT_CONF_HOST_IPS_SIZE(name_n, ip4_n, ip6_n)                                              \
    (FORT_CONF_HOST_IPS_DATA_OFF + FORT_CONF_HOST_NAME_IDS_SIZE(name_n)                            \
            + FORT_CONF_IP4_ARR_SIZE(ip4_n) + FORT_CONF_IP6_ARR_SIZE(ip6_n))

/* The map doubles its buckets when they are half filled: 65536 IPs would take 2^18 ones */
#define FORT_CONF_HOST_IPS_MAX 65535

/* The driver's table keeps each IP of the Zones and of each host() filter's name apart */
#define FORT_CONF_HOST_IPS_COUNT(name_n, zones_mask, ip_n)                                         \
    ((UINT64) (ip_n) * ((name_n) + ((zones_mask) != 0)))

typedef BOOL fort_conf_zones_ip_included_func(
        void *ctx, PCFORT_CONF_META_CONN conn, UCHAR *zone_id, UINT32 zones_mask);

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API BOOL fort_conf_ip_inlist(PCFORT_CONF_ADDR_LIST addr_list, const ip_addr_t ip, BOOL isIPv6);

FORT_API BOOL fort_conf_host_name_included(PCFORT_CONF_RULE_FILTER_HOST host, UINT64 name_id);

FORT_API PCFORT_CONF_ADDR_GROUP fort_conf_addr_group_ref(PCFORT_CONF conf, int addr_group_index);

#define fort_conf_addr_group_include_list_ref(addr_group)                                          \
    ((PFORT_CONF_ADDR_LIST) (addr_group)->data)

#define fort_conf_addr_group_exclude_list_ref(addr_group)                                          \
    ((PFORT_CONF_ADDR_LIST) ((addr_group)->data + (addr_group)->exclude_off))

typedef struct fort_conf_addr_group_ip_included_opt
{
    fort_conf_zones_ip_included_func *zone_func;
    void *ctx;
    UCHAR *zone_id;
} FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT, *PFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT;

typedef const FORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT *PCFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT;

/* Is the IP in the include or exclude list or zones, regardless of Include/Exclude All */
FORT_API BOOL fort_conf_addr_group_ip_listed(PCFORT_CONF_ADDR_GROUP addr_group,
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt, BOOL is_exclude);

FORT_API BOOL fort_conf_addr_group_ip_included(PCFORT_CONF_ADDR_GROUP addr_group,
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt);

FORT_API BOOL fort_conf_zones_ip_included(
        PCFORT_CONF_ZONES zones, PCFORT_CONF_META_CONN conn, UCHAR *zone_id, UINT32 zones_mask);

FORT_API BOOL fort_conf_zones_conn_filtered(PCFORT_CONF_ZONES zones, PCFORT_CONF_META_CONN conn,
        PFORT_CONF_ZONES_CONN_FILTERED_OPT opt, BOOL fast_check);

FORT_API BOOL fort_conf_rule_zones_empty(const FORT_CONF_RULE_ZONES rule_zones);

/* Of fort_conf_zones_conn_filtered(): not in the accepted Zones or in the rejected ones */
FORT_API BOOL fort_conf_zones_conn_rejected(const FORT_CONF_ZONES_CONN_FILTERED_OPT *opt);

FORT_API BOOL fort_conf_groups_mask_blocked(PCFORT_CONF_GROUPS groups, UINT32 groups_mask);

/* The relay is of the flow's IP version: a dual-stack socket's IPv4 one goes to the IPv6 relay */
FORT_API UINT16 fort_conf_relay_port(
        const FORT_CONF_RELAY_PORTS relay_ports, PCFORT_CONF_META_CONN conn);

/* Of the proxies' masks: 0 for no proxy */
FORT_API UINT32 fort_conf_proxy_id_mask(UCHAR proxy_id);

/* Of the binds' masks: 0 for no bind */
FORT_API UINT32 fort_conf_bind_id_mask(UCHAR bind_id);

FORT_API BOOL fort_conf_groups_rules_conn_filtered(PCFORT_CONF_GROUPS groups,
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT32 groups_mask);

FORT_API BOOL fort_conf_rules_rt_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT16 rule_id);

/* Checks the Program's Network Filters' rule */
FORT_API BOOL fort_conf_app_rule_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule);

#define fort_conf_rules_glob_rule_id(glob, is_post)                                                \
    ((is_post) ? (glob).post_rule_id : (glob).pre_rule_id)

FORT_API BOOL fort_conf_rules_glob_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, BOOL is_post);

#define fort_conf_rules_rt_rule(rt, rule_id)                                                       \
    ((PFORT_CONF_RULE) ((rt)->rules_data + (rt)->rule_offsets[rule_id]))

/* The absent rule has zero offset */
#define fort_conf_rules_rt_rule_exists(rt, rule_id)                                                \
    ((rule_id) != 0 && (rule_id) <= (rt)->max_rule_id && (rt)->rule_offsets[rule_id] != 0)

FORT_API FORT_CONF_RULES_RT fort_conf_rules_rt_make(
        PCFORT_CONF_RULES rules, PCFORT_CONF_ZONES zones, UINT64 active_periods_mask);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCONF_H
