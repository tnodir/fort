/* Fort Firewall Driver Configuration */

#include "fortconf.h"

#include <assert.h>

#include "fort_wildmatch.h"
#include "fortcmnutl.h"
#include "fortdef.h"

static_assert(sizeof(ip6_addr_t) == 16, "ip6_addr_t size mismatch");

static_assert(sizeof(FORT_CONF_FLAGS) == sizeof(UINT32), "FORT_CONF_FLAGS size mismatch");
static_assert(
        sizeof(FORT_CONF_RULE_FILTER) == sizeof(UINT32), "FORT_CONF_RULE_FILTER size mismatch");
static_assert(sizeof(FORT_CONF_RULE_ZONES) == sizeof(UINT64), "FORT_CONF_RULE_ZONES size mismatch");
static_assert(sizeof(FORT_CONF_RULE) == sizeof(UINT32), "FORT_CONF_RULE size mismatch");

static_assert((FORT_CONF_RULE_GLOBAL_MAX + FORT_CONF_RULE_SET_MAX) < 256,
        "FORT_CONF_RULE_GLOBAL_MAX count mismatch");

static_assert(sizeof(FORT_TRAF) == sizeof(UINT64), "FORT_TRAF size mismatch");
static_assert(sizeof(FORT_APP_FLAGS) == sizeof(UINT32), "FORT_APP_FLAGS size mismatch");
static_assert(sizeof(FORT_APP_DATA) == 6 * sizeof(UINT32), "FORT_APP_DATA size mismatch");
static_assert(sizeof(FORT_CONF_GROUPS) == 3 * sizeof(UINT32) + FORT_CONF_GROUP_MAX * sizeof(UINT16),
        "FORT_CONF_GROUPS size mismatch");

static_assert(
        sizeof(FORT_CONF_CONN_ACTIONS) == sizeof(UINT16), "FORT_CONF_CONN_ACTIONS size mismatch");

static BOOL fort_conf_value_inarr(const void *arr, UINT32 value, UINT32 count, UCHAR value_size)
{
    const int index = fort_value_floor_index(arr, value, count, value_size);

    return index >= 0 && fort_value_at(arr, index, value_size) == value;
}

/* The ranges' "from" values are followed by their "to" values */
static BOOL fort_conf_value_inrange(const void *range, UINT32 value, UINT32 count, UCHAR value_size)
{
    const int index = fort_value_floor_index(range, value, count, value_size);

    return index >= 0 && value <= fort_value_at(range, count + index, value_size);
}

static BOOL fort_conf_ip6_find(
        const ip6_addr_t *iparr, const ip6_addr_t *ip, UINT32 count, BOOL is_range)
{
    if (count == 0)
        return FALSE;

    int low = 0;
    int high = count - 1;

    do {
        const int mid = (low + high) / 2;
        const ip6_addr_t *mid_ip = &iparr[mid];

        const int res = fort_ip6_cmp(ip, mid_ip);
        if (res < 0)
            high = mid - 1;
        else if (res > 0)
            low = mid + 1;
        else
            return TRUE;
    } while (low <= high);

    if (!is_range)
        return FALSE;

    return high >= 0 && fort_ip6_cmp(ip, &iparr[high]) >= 0
            && fort_ip6_cmp(ip, &iparr[count + high]) <= 0;
}

static int fort_conf_blob_index(const char *arr, const char *p, UINT32 blob_len, UINT32 count)
{
    if (count == 0)
        return -1;

    int low = 0;
    int high = count - 1;

    do {
        const int mid = (low + high) / 2;
        const char *mid_p = &arr[mid * blob_len];

        const int res = fort_mem_cmp(p, mid_p, blob_len);
        if (res < 0)
            high = mid - 1;
        else if (res > 0)
            low = mid + 1;
        else
            return mid;
    } while (low <= high);

    return -1;
}

/* Just to stop on the rule sets' loops */
#define FORT_CONF_RULE_SET_LOOP_DEPTH_MAX (2 * FORT_CONF_RULE_SET_DEPTH_MAX)

#define fort_conf_proto_inarr(proto_arr, proto, count)                                             \
    fort_conf_value_inarr(proto_arr, proto, count, sizeof(UINT8))

#define fort_conf_proto_inrange(proto_range, proto, count)                                         \
    fort_conf_value_inrange(proto_range, proto, count, sizeof(UINT8))

#define fort_conf_proto_list_arr_ref(proto_list) (proto_list)->proto

#define fort_conf_proto_list_pair_ref(proto_list) &(proto_list)->proto[(proto_list)->proto_n]

#define fort_conf_port_inarr(port_arr, port, count)                                                \
    fort_conf_value_inarr(port_arr, port, count, sizeof(UINT16))

#define fort_conf_port_inrange(port_range, port, count)                                            \
    fort_conf_value_inrange(port_range, port, count, sizeof(UINT16))

#define fort_conf_port_list_arr_ref(port_list) (port_list)->port

#define fort_conf_port_list_pair_ref(port_list) &(port_list)->port[(port_list)->port_n]

#define fort_conf_ip4_inarr(iparr, ip, count)                                                      \
    fort_conf_value_inarr(iparr, ip, count, sizeof(UINT32))

#define fort_conf_ip4_inrange(iprange, ip, count)                                                  \
    fort_conf_value_inrange(iprange, ip, count, sizeof(UINT32))

#define fort_conf_addr_list_ip4_ref(addr_list) (addr_list)->ip

#define fort_conf_addr_list_pair4_ref(addr_list) &(addr_list)->ip[(addr_list)->ip_n]

#define fort_conf_ip6_inarr(iparr, ip, count)                                                      \
    fort_conf_ip6_find(iparr, ip, count, /*is_range=*/FALSE)

#define fort_conf_ip6_inrange(iprange, ip, count)                                                  \
    fort_conf_ip6_find(iprange, ip, count, /*is_range=*/TRUE)

#define fort_conf_addr_list_ip6_ref(addr6_list) ((ip6_addr_t *) (addr6_list)->ip)

#define fort_conf_addr_list_pair6_ref(addr6_list)                                                  \
    (fort_conf_addr_list_ip6_ref(addr6_list) + (addr6_list)->ip_n)

static BOOL fort_conf_proto_inlist(const UINT8 proto, PCFORT_CONF_PROTO_LIST proto_list)
{
    return fort_conf_proto_inarr(
                   fort_conf_proto_list_arr_ref(proto_list), proto, proto_list->proto_n)
            || fort_conf_proto_inrange(
                    fort_conf_proto_list_pair_ref(proto_list), proto, proto_list->pair_n);
}

static BOOL fort_conf_port_inlist(const UINT16 port, PCFORT_CONF_PORT_LIST port_list)
{
    return fort_conf_port_inarr(fort_conf_port_list_arr_ref(port_list), port, port_list->port_n)
            || fort_conf_port_inrange(
                    fort_conf_port_list_pair_ref(port_list), port, port_list->pair_n);
}

FORT_API BOOL fort_conf_ip_inlist(PCFORT_CONF_ADDR_LIST addr_list, const ip_addr_t ip, BOOL isIPv6)
{
    if (isIPv6) {
        const ip6_addr_t *ip6 = &ip.v6;
        PCFORT_CONF_ADDR_LIST addr6_list = (PCFORT_CONF_ADDR_LIST) ((PCCH) addr_list
                + FORT_CONF_ADDR4_LIST_SIZE(addr_list->ip_n, addr_list->pair_n));

        return fort_conf_ip6_inarr(fort_conf_addr_list_ip6_ref(addr6_list), ip6, addr6_list->ip_n)
                || fort_conf_ip6_inrange(
                        fort_conf_addr_list_pair6_ref(addr6_list), ip6, addr6_list->pair_n);
    } else {
        return fort_conf_ip4_inarr(fort_conf_addr_list_ip4_ref(addr_list), ip.v4, addr_list->ip_n)
                || fort_conf_ip4_inrange(
                        fort_conf_addr_list_pair4_ref(addr_list), ip.v4, addr_list->pair_n);
    }
}

FORT_API BOOL fort_conf_host_name_included(PCFORT_CONF_RULE_FILTER_HOST host, UINT64 name_id)
{
    int low = 0;
    int high = (int) host->name_n - 1;

    while (low <= high) {
        const int mid = (low + high) / 2;

        /* The filter's ids may be unaligned */
        UINT64 mid_id;
        RtlCopyMemory(&mid_id, host->name_ids + FORT_CONF_HOST_NAME_IDS_SIZE(mid), sizeof(UINT64));

        if (name_id == mid_id)
            return TRUE;

        if (name_id < mid_id) {
            high = mid - 1;
        } else {
            low = mid + 1;
        }
    }

    return FALSE;
}

FORT_API PCFORT_CONF_ADDR_GROUP fort_conf_addr_group_ref(PCFORT_CONF conf, int addr_group_index)
{
    const UINT32 *addr_group_offsets = (const UINT32 *) (conf->data + conf->addr_groups_off);
    const char *addr_group_data = (const char *) addr_group_offsets;

    return (PCFORT_CONF_ADDR_GROUP) (addr_group_data + addr_group_offsets[addr_group_index]);
}

FORT_API BOOL fort_conf_addr_group_ip_listed(PCFORT_CONF_ADDR_GROUP addr_group,
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt, BOOL is_exclude)
{
    const BOOL list_is_empty =
            is_exclude ? addr_group->exclude_is_empty : addr_group->include_is_empty;

    if (!list_is_empty) {
        PCFORT_CONF_ADDR_LIST addr_list = is_exclude
                ? fort_conf_addr_group_exclude_list_ref(addr_group)
                : fort_conf_addr_group_include_list_ref(addr_group);

        if (fort_conf_ip_inlist(addr_list, conn->remote_ip, conn->isIPv6))
            return TRUE;
    }

    const UINT32 zones_mask = is_exclude ? addr_group->exclude_zones : addr_group->include_zones;

    if (zones_mask == 0 || opt->zone_func == NULL)
        return FALSE;

    return opt->zone_func(opt->ctx, conn, opt->zone_id, zones_mask);
}

FORT_API BOOL fort_conf_addr_group_ip_included(PCFORT_CONF_ADDR_GROUP addr_group,
        PCFORT_CONF_META_CONN conn, PCFORT_CONF_ADDR_GROUP_IP_INCLUDED_OPT opt)
{
    const BOOL include_all = addr_group->include_all;
    const BOOL exclude_all = addr_group->exclude_all;

    /* Include All */
    const BOOL ip_excluded = exclude_all
            ? TRUE
            : fort_conf_addr_group_ip_listed(addr_group, conn, opt, /*is_exclude=*/TRUE);
    if (include_all)
        return !ip_excluded;

    /* Exclude All */
    const BOOL ip_included = /* include_all ? TRUE : */
            fort_conf_addr_group_ip_listed(addr_group, conn, opt, /*is_exclude=*/FALSE);
    if (exclude_all)
        return ip_included;

    /* Include or Exclude */
    return ip_included && !ip_excluded;
}

FORT_API BOOL fort_conf_zones_ip_included(
        PCFORT_CONF_ZONES zones, PCFORT_CONF_META_CONN conn, UCHAR *zone_id, UINT32 zones_mask)
{
    zones_mask &= (zones->mask & zones->enabled_mask);

    const UINT32 ips_mask = (zones_mask & conn->host_zones_mask);
    if (ips_mask != 0) {
        *zone_id = fort_bit_scan_forward(ips_mask) + 1;
        return TRUE;
    }

    while (zones_mask != 0) {
        const int zone_index = fort_bit_scan_forward(zones_mask);

        if (zone_index == -1)
            break; /* never, but to avoid static analizers warning */

        const UINT32 addr_off = zones->addr_off[zone_index];
        PCFORT_CONF_ADDR_LIST addr_list = (PCFORT_CONF_ADDR_LIST) &zones->data[addr_off];

        if (fort_conf_ip_inlist(addr_list, conn->remote_ip, conn->isIPv6)) {
            *zone_id = zone_index + 1;
            return TRUE;
        }

        zones_mask ^= (1u << zone_index);
    }

    return FALSE;
}

static BOOL fort_conf_zones_masks_conn_check(PCFORT_CONF_ZONES zones, PCFORT_CONF_META_CONN conn,
        UINT32 zones_mask, FORT_CONF_ZONES_CONN_FILTERED_RESULT *result)
{
    if (zones_mask == 0)
        return FALSE;

    result->filtered = TRUE;
    result->included =
            (UCHAR) fort_conf_zones_ip_included(zones, conn, &result->zone_id, zones_mask);

    return TRUE;
}

FORT_API BOOL fort_conf_zones_conn_filtered(PCFORT_CONF_ZONES zones, PCFORT_CONF_META_CONN conn,
        PFORT_CONF_ZONES_CONN_FILTERED_OPT opt, BOOL fast_check)
{
    const BOOL reject_filtered = fort_conf_zones_masks_conn_check(
            zones, conn, opt->rule_zones.reject_mask, &opt->reject);

    const BOOL rejected = (reject_filtered && opt->reject.included);
    if (rejected && fast_check)
        return TRUE;

    const BOOL accept_filtered = fort_conf_zones_masks_conn_check(
            zones, conn, opt->rule_zones.accept_mask, &opt->accept);

    return reject_filtered || accept_filtered;
}

FORT_API BOOL fort_conf_rule_zones_empty(const FORT_CONF_RULE_ZONES rule_zones)
{
    return rule_zones.accept_mask == 0 && rule_zones.reject_mask == 0;
}

FORT_API BOOL fort_conf_zones_conn_rejected(const FORT_CONF_ZONES_CONN_FILTERED_OPT *opt)
{
    return opt->reject.included || (opt->accept.filtered && !opt->accept.included);
}

FORT_API BOOL fort_conf_groups_mask_blocked(PCFORT_CONF_GROUPS groups, UINT32 groups_mask)
{
    /* Ignore the Groups which don't exist anymore */
    groups_mask &= groups->mask;

    if (groups_mask == 0)
        return FALSE; /* the App is not in any Group */

    const UINT32 enabled_mask = (groups_mask & groups->enabled_mask);

    /* Any of the App's exclusive Groups must be enabled */
    const UINT32 excl_mask = (groups_mask & groups->exclusive_mask);
    if (excl_mask != 0) {
        return (excl_mask & enabled_mask) == 0;
    }

    /* Any of the App's Groups must be enabled */
    return enabled_mask == 0;
}

FORT_API UINT16 fort_conf_relay_port(
        const FORT_CONF_RELAY_PORTS relay_ports, PCFORT_CONF_META_CONN conn)
{
    if (conn->ip_proto == IpProto_UDP) {
        return conn->isIPv6 ? relay_ports.udp_port6 : relay_ports.udp_port4;
    }

    return conn->isIPv6 ? relay_ports.tcp_port6 : relay_ports.tcp_port4;
}

FORT_API UINT32 fort_conf_proxy_id_mask(UCHAR proxy_id)
{
    if (proxy_id == 0 || proxy_id > FORT_CONF_PROXY_MAX)
        return 0;

    return 1u << (proxy_id - 1);
}

FORT_API BOOL fort_conf_groups_rules_conn_filtered(PCFORT_CONF_GROUPS groups,
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT32 groups_mask)
{
    /* Only the App's existing and enabled Groups */
    groups_mask &= (groups->mask & groups->enabled_mask);

    while (groups_mask != 0) {
        const int group_index = fort_bit_scan_forward(groups_mask);
        if (group_index < 0 || group_index >= FORT_CONF_GROUP_MAX)
            break;

        groups_mask ^= (1u << group_index);

        const UINT16 rule_id = groups->rule_ids[group_index];
        if (rule_id != 0 && fort_conf_rules_rt_conn_filtered(rules_rt, conn, rule_id))
            return TRUE; /* filtered by the Group's Rule */
    }

    return FALSE;
}

FORT_API BOOL fort_conf_app_exe_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    const UINT16 path_len = path->len;

    if (path_len != app_entry->path_len)
        return FALSE;

    return fort_mem_eql(path->buffer, app_entry->path, path_len);
}

static BOOL fort_conf_app_wild_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    return wildmatch(app_entry->path, path->buffer) == WM_MATCH;
}

typedef BOOL fort_conf_app_equal_func(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path);

typedef struct fort_conf_app_find_loop_opt
{
    UINT32 apps_off;
    UINT16 apps_n;
    fort_conf_app_equal_func *app_equal_func;
} FORT_CONF_APP_FIND_LOOP_OPT, *PFORT_CONF_APP_FIND_LOOP_OPT;

typedef const FORT_CONF_APP_FIND_LOOP_OPT *PCFORT_CONF_APP_FIND_LOOP_OPT;

static PCFORT_APP_ENTRY fort_conf_app_find_loop(
        PCFORT_CONF conf, PCFORT_APP_PATH path, PCFORT_CONF_APP_FIND_LOOP_OPT opt)
{
    UINT16 apps_n = opt->apps_n;

    if (apps_n == 0)
        return NULL;

    const char *app_entries = (const char *) (conf->data + opt->apps_off);

    fort_conf_app_equal_func *app_equal_func = opt->app_equal_func;

    do {
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) app_entries;

        if (app_equal_func(app_entry, path))
            return app_entry;

        app_entries += fort_conf_app_entry_size(app_entry);
    } while (--apps_n != 0);

    return NULL;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_entry_find_result(PCFORT_APP_ENTRY app_entry)
{
    FORT_CONF_APP_FIND_RESULT app = { 0 };

    if (app_entry != NULL) {
        app.data = app_entry->app_data;
        app.rule = fort_conf_app_entry_rule(app_entry);
    }

    return app;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_exe_find(
        PCFORT_CONF conf, PVOID context, PCFORT_APP_PATH path)
{
    UNUSED(context);

    const FORT_CONF_APP_FIND_LOOP_OPT opt = {
        .apps_off = conf->exe_apps_off,
        .apps_n = conf->exe_apps_n,
        .app_equal_func = fort_conf_app_exe_equal,
    };

    return fort_conf_app_entry_find_result(fort_conf_app_find_loop(conf, path, &opt));
}

inline static PCFORT_APP_ENTRY fort_conf_app_wild_find(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
    const FORT_CONF_APP_FIND_LOOP_OPT opt = {
        .apps_off = conf->wild_apps_off,
        .apps_n = conf->wild_apps_n,
        .app_equal_func = fort_conf_app_wild_equal,
    };

    return fort_conf_app_find_loop(conf, path, &opt);
}

typedef struct fort_conf_app_prefix_find_arg
{
    const UINT32 *app_offsets;
    const char *app_entries;
    PCWSTR path;

    int high; /* the last entry's index to search */
    UINT16 path_n; /* the path's chars to compare */

    /* Found entry */
    int index;
    UINT16 common_n;
    PCFORT_APP_ENTRY app_entry;
} FORT_CONF_APP_PREFIX_FIND_ARG, *PFORT_CONF_APP_PREFIX_FIND_ARG;

/* Find the greatest entry, which is not greater than the path's first path_n chars */
static BOOL fort_conf_app_prefix_find_entry(PFORT_CONF_APP_PREFIX_FIND_ARG pfa)
{
    BOOL res = FALSE;
    int low = 0;
    int high = pfa->high;

    while (low <= high) {
        const int mid = (low + high) / 2;
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) (pfa->app_entries + pfa->app_offsets[mid]);

        /* Compare the path's first path_n chars with the entry, as the UI sorts */
        FORT_STRING_CMP_ARG sca = {
            .s1 = pfa->path,
            .s2 = app_entry->path,
            .n1 = pfa->path_n,
            .n2 = app_entry->path_len / sizeof(WCHAR),
        };

        if (fort_string_cmp(&sca) < 0) {
            high = mid - 1;
        } else {
            low = mid + 1;

            pfa->index = mid;
            pfa->common_n = sca.common_n;
            pfa->app_entry = app_entry;
            res = TRUE;
        }
    }

    return res;
}

inline static PCFORT_APP_ENTRY fort_conf_app_prefix_find(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
    const UINT16 count = conf->prefix_apps_n;
    if (count == 0)
        return NULL;

    const UINT32 *app_offsets = (const UINT32 *) (conf->data + conf->prefix_apps_off);

    FORT_CONF_APP_PREFIX_FIND_ARG pfa = {
        .app_offsets = app_offsets,
        .app_entries = (const char *) (app_offsets + count + 1),
        .path = path->buffer,
        .high = count - 1,
        .path_n = path->len / sizeof(WCHAR),
    };

    while (fort_conf_app_prefix_find_entry(&pfa)) {
        /* The greatest prefix of the path is the longest one */
        if (pfa.common_n == pfa.app_entry->path_len / sizeof(WCHAR)) {
            return pfa.app_entry;
        }

        /* Shorter prefixes are prefixes of the common part too and are less than the entry */
        pfa.path_n = pfa.common_n;
        pfa.high = pfa.index - 1;
    }

    return NULL;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        fort_conf_app_exe_find_func *exe_find_func, PVOID exe_context)
{
    const FORT_CONF_APP_FIND_RESULT app = exe_find_func(conf, exe_context, path);
    if (app.data.flags.found != 0)
        return app;

    PCFORT_APP_ENTRY app_entry = fort_conf_app_wild_find(conf, path);
    if (app_entry == NULL) {
        app_entry = fort_conf_app_prefix_find(conf, path);
    }

    return fort_conf_app_entry_find_result(app_entry);
}

inline static BOOL fort_conf_rules_rt_conn_filtered_zones_result(PFORT_CONF_META_CONN conn,
        PCFORT_CONF_RULE rule, const FORT_CONF_ZONES_CONN_FILTERED_OPT opt)
{
    if (rule->inline_zones) {
        conn->zones_accept_filtered = opt.accept.filtered;
        conn->zones_reject_filtered = opt.reject.filtered;
        conn->zones_accepted = (UCHAR) (!opt.accept.filtered || opt.accept.included);
        conn->zones_rejected = (UCHAR) (opt.reject.filtered && opt.reject.included);
        return FALSE;
    }

    if (fort_conf_zones_conn_rejected(&opt))
        return FALSE;

    conn->act.zone_id = opt.accept.zone_id;
    conn->act.blocked = (UCHAR) rule->blocked;
    conn->act.drop_blocked = FALSE;
    conn->act.ask = (UCHAR) rule->ask;
    return TRUE;
}

inline static BOOL fort_conf_rules_rt_conn_filtered_zones(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    /* The zones() filter checks the rule's own inline zones only */
    conn->zones_accept_filtered = conn->zones_reject_filtered = FALSE;

    PCFORT_CONF_ZONES zones = rule->has_zones ? rules_rt->zones : NULL;
    if (!zones)
        return FALSE;

    FORT_CONF_ZONES_CONN_FILTERED_OPT opt = {
        .rule_zones = *((PCFORT_CONF_RULE_ZONES) (rule + 1)),
    };

    if (fort_conf_zones_conn_filtered(zones, conn, &opt, /*fast_check=*/!rule->inline_zones)) {
        return fort_conf_rules_rt_conn_filtered_zones_result(conn, rule, opt);
    }

    return FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check(
        PCFORT_CONF_RULE_FILTER rule_filter, PFORT_CONF_META_CONN conn);

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_list_check(
        PCFORT_CONF_RULE_FILTER rule_filter, PFORT_CONF_META_CONN conn, const BOOL isAnd)
{
    const char *end = (const char *) rule_filter + rule_filter->size;
    const char *data = (const char *) (rule_filter + 1);

    FORT_CONN_FILTER_RESULT list_filter_res = 0;

    do {
        PCFORT_CONF_RULE_FILTER sub_filter = (PCFORT_CONF_RULE_FILTER) data;

        const FORT_CONN_FILTER_RESULT filter_res = fort_conf_rule_filter_check(sub_filter, conn);

        const BOOL is_filter_res = (filter_res & FORT_CONN_FILTER_RESULT_TRUE) != 0;

        if (isAnd ? !is_filter_res : is_filter_res) {
            return isAnd ? 0 : filter_res;
        }

        list_filter_res |= filter_res;

        data += sub_filter->size;
    } while (data < end);

    return isAnd ? list_filter_res : 0;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_address(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_ip_inlist(data, conn->remote_ip, conn->isIPv6) ? FORT_CONN_FILTER_RESULT_TRUE
                                                                    : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_port(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_port_inlist(conn->remote_port, data) ? FORT_CONN_FILTER_RESULT_TRUE
                                                          : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_local_address(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_ip_inlist(data, conn->local_ip, conn->isIPv6) ? FORT_CONN_FILTER_RESULT_TRUE
                                                                   : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_local_port(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_port_inlist(conn->local_port, data) ? FORT_CONN_FILTER_RESULT_TRUE
                                                         : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_protocol(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_proto_inlist(conn->ip_proto, data) ? FORT_CONN_FILTER_RESULT_TRUE
                                                        : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_ip_version(
        PFORT_CONF_META_CONN conn, const void *data)
{
    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    const UINT16 conn_flags =
            (conn->isIPv6 ? FORT_RULE_FILTER_IP_VERSION_6 : FORT_RULE_FILTER_IP_VERSION_4);

    return (flags & conn_flags) != 0 ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_direction(
        PFORT_CONF_META_CONN conn, const void *data)
{
    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    const UINT16 conn_flags =
            (conn->inbound ? FORT_RULE_FILTER_DIRECTION_IN : FORT_RULE_FILTER_DIRECTION_OUT);

    return (flags & conn_flags) != 0 ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

inline static BOOL fort_conf_rule_filter_check_zones_accepted(PFORT_CONF_META_CONN conn)
{
    return conn->zones_accept_filtered && conn->zones_accepted;
}

inline static BOOL fort_conf_rule_filter_check_zones_rejected(PFORT_CONF_META_CONN conn)
{
    return conn->zones_reject_filtered && conn->zones_rejected;
}

inline static BOOL fort_conf_rule_filter_check_zones_result(PFORT_CONF_META_CONN conn)
{
    return conn->zones_accepted && !conn->zones_rejected;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_zones(
        PFORT_CONF_META_CONN conn, const void *data)
{
    if (!(conn->zones_accept_filtered || conn->zones_reject_filtered))
        return FORT_CONN_FILTER_RESULT_FALSE;

    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    BOOL zones_filtered;

    switch (flags) {
    case FORT_RULE_FILTER_ZONES_ACCEPTED: {
        zones_filtered = fort_conf_rule_filter_check_zones_accepted(conn);
    } break;
    case FORT_RULE_FILTER_ZONES_REJECTED: {
        zones_filtered = fort_conf_rule_filter_check_zones_rejected(conn);
    } break;
    default: {
        zones_filtered = fort_conf_rule_filter_check_zones_result(conn);
    } break;
    }

    return zones_filtered ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_area(
        PFORT_CONF_META_CONN conn, const void *data)
{
    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    const UINT16 conn_flags = (conn->is_loopback ? FORT_RULE_FILTER_AREA_LOCALHOST : 0)
            | ((conn->is_local_net) ? FORT_RULE_FILTER_AREA_LAN : 0)
            | (!(conn->is_loopback || conn->is_local_net) ? FORT_RULE_FILTER_AREA_INET : 0);

    return (flags & conn_flags) != 0 ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_profile(
        PFORT_CONF_META_CONN conn, const void *data)
{
    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    const UINT16 conn_flags = (1 << conn->profile_id);

    return (flags & conn_flags) != 0 ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_action(
        PFORT_CONF_META_CONN conn, const void *data)
{
    UNUSED(conn);

    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    /* The action is applied only by the matched filters */
    FORT_CONN_FILTER_RESULT action_res =
            FORT_CONN_FILTER_RESULT_TRUE | FORT_CONN_FILTER_RESULT_RULE_FILTER_ACTION;

    const UINT16 block_flags = FORT_RULE_FILTER_ACTION_BLOCK | FORT_RULE_FILTER_ACTION_DROP
            | FORT_RULE_FILTER_ACTION_ASK;

    if ((flags & block_flags) != 0) {
        action_res |= FORT_CONN_FILTER_RESULT_ACTION_BLOCK;
    }

    if ((flags & FORT_RULE_FILTER_ACTION_DROP) != 0) {
        action_res |= FORT_CONN_FILTER_RESULT_ACTION_DROP;
    }

    if ((flags & FORT_RULE_FILTER_ACTION_ASK) != 0) {
        action_res |= FORT_CONN_FILTER_RESULT_ACTION_ASK;
    }

    return action_res;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_option(
        PFORT_CONF_META_CONN conn, const void *data)
{
    UNUSED(conn);

    const UINT16 flags = ((PCFORT_CONF_RULE_FILTER_FLAGS) data)->flags;

    /* The options are applied only by the matched filters */
    return FORT_CONN_FILTER_RESULT_TRUE | flags;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_port_protocol(
        PFORT_CONF_META_CONN conn, const void *data, UCHAR proto)
{
    if (conn->ip_proto != proto) {
        return FORT_CONN_FILTER_RESULT_FALSE;
    }

    return fort_conf_rule_filter_check_port(conn, data);
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_port_tcp(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_rule_filter_check_port_protocol(conn, data, IpProto_TCP);
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_port_udp(
        PFORT_CONF_META_CONN conn, const void *data)
{
    return fort_conf_rule_filter_check_port_protocol(conn, data, IpProto_UDP);
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_host(
        PFORT_CONF_META_CONN conn, const void *data)
{
    PCFORT_CONF_RULE_FILTER_HOST host = data;

    if (host->name_n == 0 || conn->host_ip_included == NULL)
        return FORT_CONN_FILTER_RESULT_FALSE;

    return conn->host_ip_included(conn->host_ip_ctx, conn, host) ? FORT_CONN_FILTER_RESULT_TRUE
                                                                 : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_country(
        PFORT_CONF_META_CONN conn, const void *data)
{
    PCFORT_CONF_RULE_FILTER_COUNTRY country = data;

    return fort_conf_value_inarr(country->codes, conn->country, country->country_n, sizeof(UINT16))
            ? FORT_CONN_FILTER_RESULT_TRUE
            : FORT_CONN_FILTER_RESULT_FALSE;
}

static BOOL fort_conf_rule_filter_path_matched(
        PCFORT_CONF_RULE_FILTER_PATH_ENTRY entry, PCFORT_APP_PATH path)
{
    const UINT16 entry_len = entry->len * sizeof(WCHAR);

    switch (entry->type) {
    case FORT_RULE_FILTER_PATH_TYPE_EXACT:
        return path->len == entry_len && fort_mem_eql(path->buffer, entry->path, entry_len);
    case FORT_RULE_FILTER_PATH_TYPE_PREFIX:
        return path->len >= entry_len && fort_mem_eql(path->buffer, entry->path, entry_len);
    default:
        return wildmatch(entry->path, path->buffer) == WM_MATCH;
    }
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_path(
        PFORT_CONF_META_CONN conn, const void *data)
{
    PCFORT_CONF_RULE_FILTER_PATH path_filter = data;

    const char *entry_data = path_filter->entries;

    for (UINT16 path_n = path_filter->path_n; path_n != 0; --path_n) {
        PCFORT_CONF_RULE_FILTER_PATH_ENTRY entry = (PCFORT_CONF_RULE_FILTER_PATH_ENTRY) entry_data;

        if (fort_conf_rule_filter_path_matched(entry, &conn->real_path))
            return FORT_CONN_FILTER_RESULT_TRUE;

        entry_data += FORT_CONF_RULE_FILTER_PATH_ENTRY_SIZE(entry->len);
    }

    return FORT_CONN_FILTER_RESULT_FALSE;
}

typedef FORT_CONN_FILTER_RESULT (*FORT_CONF_RULE_FILTER_CHECK_FUNC)(
        PFORT_CONF_META_CONN conn, const void *data);

static const FORT_CONF_RULE_FILTER_CHECK_FUNC fort_conf_rule_filter_check_funcList[] = {
    &fort_conf_rule_filter_check_address, // FORT_RULE_FILTER_TYPE_ADDRESS,
    &fort_conf_rule_filter_check_port, // FORT_RULE_FILTER_TYPE_PORT,
    &fort_conf_rule_filter_check_local_address, // FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS,
    &fort_conf_rule_filter_check_local_port, // FORT_RULE_FILTER_TYPE_LOCAL_PORT,
    &fort_conf_rule_filter_check_protocol, // FORT_RULE_FILTER_TYPE_PROTOCOL,
    &fort_conf_rule_filter_check_ip_version, // FORT_RULE_FILTER_TYPE_IP_VERSION,
    &fort_conf_rule_filter_check_direction, // FORT_RULE_FILTER_TYPE_DIRECTION,
    &fort_conf_rule_filter_check_zones, // FORT_RULE_FILTER_TYPE_ZONES,
    &fort_conf_rule_filter_check_host, // FORT_RULE_FILTER_TYPE_HOST,
    &fort_conf_rule_filter_check_area, // FORT_RULE_FILTER_TYPE_AREA,
    &fort_conf_rule_filter_check_profile, // FORT_RULE_FILTER_TYPE_PROFILE,
    &fort_conf_rule_filter_check_action, // FORT_RULE_FILTER_TYPE_ACTION,
    &fort_conf_rule_filter_check_option, // FORT_RULE_FILTER_TYPE_OPTION,
    &fort_conf_rule_filter_check_country, // FORT_RULE_FILTER_TYPE_COUNTRY,
    &fort_conf_rule_filter_check_path, // FORT_RULE_FILTER_TYPE_PATH,
    // Complex types
    &fort_conf_rule_filter_check_port_tcp, // FORT_RULE_FILTER_TYPE_PORT_TCP,
    &fort_conf_rule_filter_check_port_udp, // FORT_RULE_FILTER_TYPE_PORT_UDP,
};

inline static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_empty(
        PCFORT_CONF_META_CONN conn, const int filter_type)
{
    switch (filter_type) {
    case FORT_RULE_FILTER_TYPE_PORT_TCP:
    case FORT_RULE_FILTER_TYPE_PORT_UDP: {
        /* The protocol is checked even without the ports */
        const UCHAR proto =
                (filter_type == FORT_RULE_FILTER_TYPE_PORT_TCP) ? IpProto_TCP : IpProto_UDP;

        return (conn->ip_proto == proto) ? FORT_CONN_FILTER_RESULT_TRUE
                                         : FORT_CONN_FILTER_RESULT_FALSE;
    }
    default:
        return FORT_CONN_FILTER_RESULT_TRUE;
    }
}

inline static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_type(
        PCFORT_CONF_RULE_FILTER rule_filter, PFORT_CONF_META_CONN conn, const int filter_type)
{
    if (rule_filter->is_empty) {
        return fort_conf_rule_filter_check_empty(conn, filter_type);
    }

    const FORT_CONF_RULE_FILTER_CHECK_FUNC func = fort_conf_rule_filter_check_funcList[filter_type];

    const void *data = (const void *) (rule_filter + 1);

    return func(conn, data);
}

static BOOL fort_conf_rule_filter_equal_address(PCFORT_CONF_META_CONN conn)
{
    const UINT32 len = conn->isIPv6 ? sizeof(ip6_addr_t) : sizeof(UINT32);

    return fort_mem_eql(conn->local_ip.data, conn->remote_ip.data, len);
}

static BOOL fort_conf_rule_filter_equal_port(PCFORT_CONF_META_CONN conn)
{
    return conn->local_port == conn->remote_port;
}

typedef BOOL (*FORT_CONF_RULE_FILTER_EQUAL_FUNC)(PCFORT_CONF_META_CONN conn);

static const FORT_CONF_RULE_FILTER_EQUAL_FUNC fort_conf_rule_filter_equal_funcList[] = {
    &fort_conf_rule_filter_equal_address, // FORT_RULE_FILTER_TYPE_ADDRESS,
    &fort_conf_rule_filter_equal_port, // FORT_RULE_FILTER_TYPE_PORT,
    &fort_conf_rule_filter_equal_address, // FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS,
    &fort_conf_rule_filter_equal_port, // FORT_RULE_FILTER_TYPE_LOCAL_PORT,
    NULL, // FORT_RULE_FILTER_TYPE_PROTOCOL,
    NULL, // FORT_RULE_FILTER_TYPE_IP_VERSION,
    NULL, // FORT_RULE_FILTER_TYPE_DIRECTION,
    NULL, // FORT_RULE_FILTER_TYPE_ZONES,
    NULL, // FORT_RULE_FILTER_TYPE_HOST,
    NULL, // FORT_RULE_FILTER_TYPE_AREA,
    NULL, // FORT_RULE_FILTER_TYPE_PROFILE,
    NULL, // FORT_RULE_FILTER_TYPE_ACTION,
    NULL, // FORT_RULE_FILTER_TYPE_OPTION,
    NULL, // FORT_RULE_FILTER_TYPE_COUNTRY,
    NULL, // FORT_RULE_FILTER_TYPE_PATH,
    // Complex types
    &fort_conf_rule_filter_equal_port, // FORT_RULE_FILTER_TYPE_PORT_TCP,
    &fort_conf_rule_filter_equal_port, // FORT_RULE_FILTER_TYPE_PORT_UDP,
};

inline static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_equal(
        PCFORT_CONF_META_CONN conn, const int filter_type)
{
    const FORT_CONF_RULE_FILTER_EQUAL_FUNC func = fort_conf_rule_filter_equal_funcList[filter_type];
    if (func == NULL)
        return FORT_CONN_FILTER_RESULT_TRUE;

    return func(conn) ? FORT_CONN_FILTER_RESULT_TRUE : FORT_CONN_FILTER_RESULT_FALSE;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check_values(
        PCFORT_CONF_RULE_FILTER rule_filter, PFORT_CONF_META_CONN conn, const int filter_type)
{
    if (filter_type < FORT_RULE_FILTER_TYPE_ADDRESS || filter_type >= FORT_RULE_FILTER_TYPE_LIST_OR)
        return FORT_CONN_FILTER_RESULT_FALSE;

    FORT_CONN_FILTER_RESULT filter_res =
            fort_conf_rule_filter_check_type(rule_filter, conn, filter_type);

    /* Equal values? */
    {
        const BOOL is_filter_res = (filter_res & FORT_CONN_FILTER_RESULT_TRUE) != 0;

        if (is_filter_res && rule_filter->equal_values) {
            filter_res = fort_conf_rule_filter_check_equal(conn, filter_type);
        }
    }

    return filter_res;
}

static FORT_CONN_FILTER_RESULT fort_conf_rule_filter_check(
        PCFORT_CONF_RULE_FILTER rule_filter, PFORT_CONF_META_CONN conn)
{
    assert(rule_filter->size != 0);

    const int filter_type = rule_filter->type;

    FORT_CONN_FILTER_RESULT filter_res;

    switch (filter_type) {
    case FORT_RULE_FILTER_TYPE_LIST_OR: {
        filter_res = fort_conf_rule_filter_list_check(rule_filter, conn, /*isAnd=*/FALSE);
    } break;
    case FORT_RULE_FILTER_TYPE_LIST_AND: {
        filter_res = fort_conf_rule_filter_list_check(rule_filter, conn, /*isAnd=*/TRUE);
    } break;
    default: {
        filter_res = fort_conf_rule_filter_check_values(rule_filter, conn, filter_type);
    } break;
    }

    /* Is Not? (also for the lists) */
    if (rule_filter->is_not) {
        filter_res ^= FORT_CONN_FILTER_RESULT_TRUE;
    }

    return filter_res;
}

inline static BOOL fort_conf_rules_rt_conn_filtered_filters(
        PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    if (!rule->has_filters)
        return FALSE;

    PCFORT_CONF_RULE_FILTER rule_filter =
            (PCFORT_CONF_RULE_FILTER) ((PCCH) rule + FORT_CONF_RULE_SIZE(rule));

    const FORT_CONN_FILTER_RESULT filter_res = fort_conf_rule_filter_check(rule_filter, conn);

    if ((filter_res & FORT_CONN_FILTER_RESULT_TRUE) != 0) {

        const BOOL has_action = (filter_res & FORT_CONN_FILTER_RESULT_RULE_FILTER_ACTION) != 0;

        conn->act.blocked = has_action ? (filter_res & FORT_CONN_FILTER_RESULT_ACTION_BLOCK) != 0
                                       : (UCHAR) rule->blocked;
        conn->act.drop_blocked = (filter_res & FORT_CONN_FILTER_RESULT_ACTION_DROP) != 0;
        conn->act.ask = has_action ? (filter_res & FORT_CONN_FILTER_RESULT_ACTION_ASK) != 0
                                   : (UCHAR) rule->ask;

        conn->act.conn_log |= (filter_res & FORT_CONN_FILTER_RESULT_CONN_LOG) != 0;
        conn->act.conn_nolog |= (filter_res & FORT_CONN_FILTER_RESULT_CONN_NOLOG) != 0;

        conn->act.conn_alert |= (filter_res & FORT_CONN_FILTER_RESULT_CONN_ALERT) != 0;

        return TRUE;
    }

    return FALSE;
}

static BOOL fort_conf_rules_rt_conn_filtered_depth(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT16 rule_id, int depth);

inline static BOOL fort_conf_rules_rt_conn_filtered_sets(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule, int depth)
{
    const UINT16 *rule_ids =
            (const UINT16 *) ((PCCH) rule + FORT_CONF_RULE_SET_INDEXES_OFFSET(rule));

    const int set_count = rule->set_count;

    for (int i = 0; i < set_count; ++i) {
        const UINT16 rule_id = rule_ids[i];

        if (fort_conf_rules_rt_conn_filtered_depth(rules_rt, conn, rule_id, depth + 1))
            return TRUE;
    }

    return FALSE;
}

inline static BOOL fort_conf_rules_rt_conn_filtered_terminate(
        PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    /* Terminating Rule? */
    if (rule->terminate) {
        conn->act.blocked = (UCHAR) rule->term_blocked;
        conn->act.drop_blocked = (UCHAR) rule->term_drop;
        conn->act.ask = (UCHAR) rule->term_ask;
        conn->act.conn_alert = (UCHAR) rule->term_alert;
        conn->act.terminated = TRUE;
        return TRUE;
    }

    return FALSE;
}

inline static BOOL fort_conf_rules_rt_conn_filtered_check(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule, int depth)
{
    const BOOL is_filter_res = fort_conf_rules_rt_conn_filtered_zones(rules_rt, conn, rule)
            || fort_conf_rules_rt_conn_filtered_filters(conn, rule);

    const BOOL is_exclusive = (rule->exclusive && !rule->blocked);

    const BOOL is_exclusive_filtered = (is_exclusive ? !is_filter_res : is_filter_res);

    if (is_exclusive_filtered || rule->set_count == 0) {
        return is_filter_res;
    }

    return fort_conf_rules_rt_conn_filtered_sets(rules_rt, conn, rule, depth);
}

inline static BOOL fort_conf_rules_rt_rule_active(
        PCFORT_CONF_RULES_RT rules_rt, PCFORT_CONF_RULE rule)
{
    if (!rule->enabled)
        return FALSE;

    const UCHAR period_id = rule->period_id;
    if (period_id == 0)
        return TRUE; /* no Time Period */

    return (rules_rt->active_periods_mask & ((UINT64) 1 << (period_id - 1))) != 0;
}

static BOOL fort_conf_rules_rt_rule_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule, int depth)
{
    const FORT_CONF_CONN_ACTIONS act = conn->act;

    if (!fort_conf_rules_rt_conn_filtered_check(rules_rt, conn, rule, depth)) {
        /* The not filtered rule's filters mustn't change the connection's actions and zone */
        conn->act = act;

        if (!fort_conf_rules_rt_conn_filtered_terminate(conn, rule))
            return FALSE;
    }

    conn->act.conn_log |= conn->act.blocked ? rule->log_blocked_conn : rule->log_allowed_conn;
    conn->act.conn_nolog |= !conn->act.conn_log;

    return TRUE;
}

inline static void fort_conf_rules_rt_conn_add_rule_id(
        PFORT_CONF_META_CONN conn, UINT16 rule_id, int depth)
{
    if (depth == 0) {
        conn->rule_id = rule_id; /* the top filtered rule */
        return;
    }

    /* The deepest filtered sub-rule is added first, then its parents */
    const int index = depth - 1;

    if (conn->sub_rule_ids_count == 0) {
        conn->sub_rule_ids_count =
                (UCHAR) (index < FORT_CONF_SUB_RULE_IDS_MAX ? depth : FORT_CONF_SUB_RULE_IDS_MAX);
    }

    if (index < FORT_CONF_SUB_RULE_IDS_MAX) {
        conn->sub_rule_ids[index] = rule_id;
    }
}

static BOOL fort_conf_rules_rt_conn_filtered_depth(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT16 rule_id, int depth)
{
    if (depth > FORT_CONF_RULE_SET_LOOP_DEPTH_MAX)
        return FALSE;

    if (!fort_conf_rules_rt_rule_exists(rules_rt, rule_id))
        return FALSE;

    PCFORT_CONF_RULE rule = fort_conf_rules_rt_rule(rules_rt, rule_id);

    if (!fort_conf_rules_rt_rule_active(rules_rt, rule))
        return FALSE;

    if (!fort_conf_rules_rt_rule_conn_filtered(rules_rt, conn, rule, depth))
        return FALSE;

    fort_conf_rules_rt_conn_add_rule_id(conn, rule_id, depth);

    return TRUE;
}

FORT_API BOOL fort_conf_rules_rt_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, UINT16 rule_id)
{
    return fort_conf_rules_rt_conn_filtered_depth(rules_rt, conn, rule_id, /*depth=*/0);
}

FORT_API BOOL fort_conf_app_rule_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    /* The Program's rule has no zones and Time Period: the Rules are of its set, the top ones */
    return fort_conf_rules_rt_rule_conn_filtered(rules_rt, conn, rule, /*depth=*/-1);
}

FORT_API BOOL fort_conf_rules_glob_conn_filtered(
        PCFORT_CONF_RULES_RT rules_rt, PFORT_CONF_META_CONN conn, BOOL is_post)
{
    const UINT16 rule_id = fort_conf_rules_glob_rule_id(rules_rt->glob, is_post);

    return fort_conf_rules_rt_conn_filtered(rules_rt, conn, rule_id);
}

FORT_API FORT_CONF_RULES_RT fort_conf_rules_rt_make(
        PCFORT_CONF_RULES rules, PCFORT_CONF_ZONES zones, UINT64 active_periods_mask)
{
    const FORT_CONF_RULES_RT rules_rt = {
        .max_rule_id = rules->max_rule_id,
        .glob = rules->glob,
        .active_periods_mask = active_periods_mask,
        .rule_offsets = (PUINT32) rules->data - 1, /* exclude zero index */
        .rules_data = rules->data,
        .zones = zones,
    };
    return rules_rt;
}
