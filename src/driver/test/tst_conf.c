/* Fort Firewall Driver: Test: Configuration */

#include "test.h"

#include "../common/fortconf.h"
#include "../common/fortconf_app.h"
#include "../common/fortconf_bind.h"
#include "../common/fortconf_proxy.h"
#include "../common/fortdef.h"

#define TEST_ID_BIT(id) (1u << ((id) - 1))

static void test_conf_groups(void)
{
    /* Groups 1, 2, 31, 32 are non-exclusive; 3, 4 are exclusive. Enabled: 1, 3, 31. */
    const FORT_CONF_GROUPS groups = {
        .mask = TEST_ID_BIT(1) | TEST_ID_BIT(2) | TEST_ID_BIT(3) | TEST_ID_BIT(4) | TEST_ID_BIT(31)
                | TEST_ID_BIT(32),
        .enabled_mask = TEST_ID_BIT(1) | TEST_ID_BIT(3) | TEST_ID_BIT(31),
        .exclusive_mask = TEST_ID_BIT(3) | TEST_ID_BIT(4),
    };

#define TEST_BLOCKED(m) fort_conf_groups_mask_blocked(&groups, (m))

    assert(!TEST_BLOCKED(0)); /* not in any Group */

    assert(!TEST_BLOCKED(TEST_ID_BIT(1))); /* non-exclusive enabled */
    assert(TEST_BLOCKED(TEST_ID_BIT(2))); /* non-exclusive disabled */
    assert(!TEST_BLOCKED(TEST_ID_BIT(1) | TEST_ID_BIT(2))); /* any Group enabled */

    assert(!TEST_BLOCKED(TEST_ID_BIT(3))); /* exclusive enabled */
    assert(TEST_BLOCKED(TEST_ID_BIT(4))); /* exclusive disabled */
    assert(!TEST_BLOCKED(TEST_ID_BIT(3) | TEST_ID_BIT(4))); /* any exclusive enabled */

    assert(TEST_BLOCKED(TEST_ID_BIT(1) | TEST_ID_BIT(4))); /* exclusive beats non-exclusive */
    assert(!TEST_BLOCKED(TEST_ID_BIT(1) | TEST_ID_BIT(3))); /* both satisfied */
    assert(!TEST_BLOCKED(TEST_ID_BIT(2) | TEST_ID_BIT(3))); /* exclusive enabled */
    assert(TEST_BLOCKED(TEST_ID_BIT(2) | TEST_ID_BIT(4))); /* no Group enabled */
    assert(!TEST_BLOCKED(TEST_ID_BIT(2) | TEST_ID_BIT(3) | TEST_ID_BIT(4)));
    assert(TEST_BLOCKED(TEST_ID_BIT(1) | TEST_ID_BIT(31) | TEST_ID_BIT(4)));

    assert(!TEST_BLOCKED(TEST_ID_BIT(20))); /* removed Group is ignored */
    assert(TEST_BLOCKED(TEST_ID_BIT(2) | TEST_ID_BIT(20)));

    assert(!TEST_BLOCKED(TEST_ID_BIT(2) | TEST_ID_BIT(31)));
    assert(TEST_BLOCKED(TEST_ID_BIT(32))); /* the last Group id */
    assert(!TEST_BLOCKED(TEST_ID_BIT(1) | TEST_ID_BIT(32)));

#undef TEST_BLOCKED
}

static void test_conf_proxy_id_mask(void)
{
    assert(fort_conf_proxy_id_mask(0) == 0); /* no Proxy */
    assert(fort_conf_proxy_id_mask(1) == TEST_ID_BIT(1));
    assert(fort_conf_proxy_id_mask(2) == TEST_ID_BIT(2));
    assert(fort_conf_proxy_id_mask(32) == TEST_ID_BIT(32)); /* the last Proxy id */
    assert(fort_conf_proxy_id_mask(33) == 0); /* out of range */
    assert(fort_conf_proxy_id_mask(255) == 0);
}

static void test_conf_relay_port(void)
{
    const FORT_CONF_RELAY_PORTS relay_ports = {
        .tcp_port4 = 1080,
        .tcp_port6 = 1081,
        .udp_port4 = 1090,
        .udp_port6 = 1091,
    };

    FORT_CONF_META_CONN conn = { .ip_proto = IpProto_TCP };

    assert(fort_conf_relay_port(relay_ports, &conn) == 1080);

    conn.flow_ip6 = TRUE;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1081);

    conn.ip_proto = IpProto_UDP;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1091);

    conn.flow_ip6 = FALSE;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1090);

    /* Of the flow's IP version, not of the remote's */
    conn.isIPv6 = TRUE;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1090);
}

static void test_conf_proxy_zoned(void)
{
    FORT_CONF conf = { 0 };
    conf.proxies.zones[0].accept_mask = TEST_ID_BIT(1);
    conf.proxies.zones[31].reject_mask = TEST_ID_BIT(2);

    const FORT_CONF_CONN_FILTER filter = { .conf = &conf };

    assert(!fort_conf_conn_proxy_zoned(&filter, 0)); /* no Proxy */
    assert(fort_conf_conn_proxy_zoned(&filter, 1)); /* the accepted Zones */
    assert(!fort_conf_conn_proxy_zoned(&filter, 2)); /* without Zones */
    assert(fort_conf_conn_proxy_zoned(&filter, 32)); /* the rejected Zones of the last Proxy */
    assert(!fort_conf_conn_proxy_zoned(&filter, 33)); /* out of range */
}

static void test_conf_loopback_app_decided(void)
{
    FORT_CONF conf = { 0 };
    conf.flags.filter_enabled = TRUE;
    conf.flags.proxy_enabled = TRUE;
    conf.proxies.loopback_mask = TEST_ID_BIT(1);

    const FORT_CONF_CONN_FILTER filter = { .conf_flags = conf.flags, .conf = &conf };

    FORT_CONF_META_CONN conn = { .is_loopback = TRUE, .ip_proto = IpProto_TCP };
    FORT_APP_DATA app_data = { .proxy_id = 1 };

    /* The outbound loopback is checked by its App's proxy */
    assert(!fort_conf_conn_local_allowed(&conn, conf.flags, conf.proxies.relay_ports, TRUE));
    assert(conn.loopback_app_decided);

    /* ... decided by the App of the proxy filtering it */
    assert(!fort_conf_conn_loopback_unfiltered(&filter, &conn, app_data));
    assert(conn.loopback_app_decided);

    /* ... else allowed */
    app_data.proxy_id = 2;
    assert(fort_conf_conn_loopback_unfiltered(&filter, &conn, app_data));
    assert(!conn.loopback_app_decided);

    /* The filter disabled: allowed */
    conf.flags.filter_enabled = FALSE;
    conn = (FORT_CONF_META_CONN) { .is_loopback = TRUE, .ip_proto = IpProto_TCP };
    assert(fort_conf_conn_local_allowed(&conn, conf.flags, conf.proxies.relay_ports, TRUE));
    assert(!conn.loopback_app_decided);
}

static void test_conf_unknown_app_proxy(void)
{
    const FORT_APP_PATH path = { .len = 2 * sizeof(WCHAR), .buffer = L"a" };

    FORT_CONF conf = { 0 };

    FORT_CONF_APP_FIND_RESULT app = fort_conf_app_find(&conf, &path, fort_conf_app_exe_find, NULL);
    assert(app.data.flags.found == 0);
    assert(app.data.proxy_id == 0);

    conf.proxies.unknown_app_proxy_id = 2;

    app = fort_conf_app_find(&conf, &path, fort_conf_app_exe_find, NULL);
    assert(app.data.flags.found == 0);
    assert(app.data.flags.proxy_unset);
    assert(app.data.proxy_id == 2);
}

#define TEST_PATH_WILD   L"**\\ssh.exe"
#define TEST_PATH_PREFIX L"C:\\tools\\"
#define TEST_PATH_EXACT  L"C:\\app\\exact.exe"

#define TEST_PATH_LEN(s) (sizeof(s) / sizeof(WCHAR) - 1)

#define TEST_PATH_ENTRY(name, s)                                                                   \
    struct                                                                                         \
    {                                                                                              \
        UINT16 len : 14;                                                                           \
        UINT16 type : 2;                                                                           \
        WCHAR path[TEST_PATH_LEN(s) + 1];                                                          \
    } name

#define TEST_PATH_ENTRY_INIT(path_type, s)                                                         \
    { .len = TEST_PATH_LEN(s), .type = (path_type), .path = s }

typedef struct test_path_rule
{
    FORT_CONF_RULE rule;
    FORT_CONF_RULE_FILTER filter;
    UINT16 path_n;
    TEST_PATH_ENTRY(wild, TEST_PATH_WILD);
    TEST_PATH_ENTRY(prefix, TEST_PATH_PREFIX);
    TEST_PATH_ENTRY(exact, TEST_PATH_EXACT);
} TEST_PATH_RULE;

static_assert(offsetof(TEST_PATH_RULE, wild) - offsetof(TEST_PATH_RULE, path_n)
                == FORT_CONF_RULE_FILTER_PATH_OFF,
        "TEST_PATH_RULE entries offset mismatch");
static_assert(offsetof(TEST_PATH_RULE, prefix) - offsetof(TEST_PATH_RULE, wild)
                == FORT_CONF_RULE_FILTER_PATH_ENTRY_SIZE(TEST_PATH_LEN(TEST_PATH_WILD)),
        "TEST_PATH_RULE entry size mismatch");

static BOOL test_conf_path_filtered(
        PCFORT_CONF_RULE rule, const WCHAR *path, const WCHAR *real_path)
{
    const FORT_CONF_RULES_RT rules_rt = { 0 };

    FORT_CONF_META_CONN conn = {
        .path = { .len = (UINT16) (wcslen(path) * sizeof(WCHAR)), .buffer = path },
        .real_path = { .len = (UINT16) (wcslen(real_path) * sizeof(WCHAR)), .buffer = real_path },
    };

    return fort_conf_app_rule_conn_filtered(&rules_rt, &conn, rule) && conn.act.blocked;
}

static void test_conf_rule_filter_path(void)
{
    const TEST_PATH_RULE path_rule = {
        .rule = { .enabled = TRUE, .blocked = TRUE, .has_filters = TRUE },
        .filter = {
            .type = FORT_RULE_FILTER_TYPE_PATH,
            .size = sizeof(TEST_PATH_RULE) - offsetof(TEST_PATH_RULE, filter),
        },
        .path_n = 3,
        .wild = TEST_PATH_ENTRY_INIT(FORT_RULE_FILTER_PATH_TYPE_WILD, TEST_PATH_WILD),
        .prefix = TEST_PATH_ENTRY_INIT(FORT_RULE_FILTER_PATH_TYPE_PREFIX, TEST_PATH_PREFIX),
        .exact = TEST_PATH_ENTRY_INIT(FORT_RULE_FILTER_PATH_TYPE_EXACT, TEST_PATH_EXACT),
    };

    PCFORT_CONF_RULE rule = &path_rule.rule;

#define TEST_FILTERED(real_path) test_conf_path_filtered(rule, L"C:\\app\\parent.exe", (real_path))

    /* By the process's own path, not by the inherited Program's one */
    assert(!TEST_FILTERED(L"C:\\app\\parent.exe"));
    assert(TEST_FILTERED(L"C:\\windows\\system32\\openssh\\ssh.exe"));
    assert(TEST_FILTERED(L"C:\\ssh.exe"));
    assert(!TEST_FILTERED(L"C:\\windows\\system32\\openssh\\ssh.exe.bak"));

    /* A prefix */
    assert(TEST_FILTERED(L"C:\\tools\\a.exe"));
    assert(TEST_FILTERED(L"C:\\tools\\bin\\a.exe"));
    assert(!TEST_FILTERED(L"C:\\tools2\\a.exe"));
    assert(!TEST_FILTERED(L"C:\\tools"));

    /* An exact path */
    assert(TEST_FILTERED(L"C:\\app\\exact.exe"));
    assert(!TEST_FILTERED(L"C:\\app\\exact.exe2"));
    assert(!TEST_FILTERED(L"D:\\app\\exact.exe"));

    /* An empty path */
    assert(!TEST_FILTERED(L""));

#undef TEST_FILTERED
}

static void test_conf_bind_blocked(void)
{
    FORT_CONF conf = {
        .binds = { .udp_mask = TEST_ID_BIT(1), .ip4 = { [0] = 0x0A080002, [1] = 0xC0A80105 } },
    };
    FORT_CONF_CONN_FILTER filter = { .conf_flags = { .filter_enabled = TRUE }, .conf = &conf };
    FORT_APP_DATA app_data = { .bind_id = 1 };
    FORT_CONF_META_CONN conn = { .ip_proto = IpProto_TCP, .local_ip = { .v4 = 0x0A080002 } };

#define TEST_BLOCKED() fort_conf_conn_bind_blocked(&filter, &conn, app_data)

    assert(!TEST_BLOCKED()); /* of the interface's address */

    app_data.bind_id = 2;
    assert(TEST_BLOCKED()); /* of another interface's one */
    assert(conn.act.blocked && conn.reason == FORT_CONN_REASON_BIND_BLOCKED);

    app_data.bind_id = 0;
    assert(!TEST_BLOCKED()); /* not bound */

    app_data.bind_id = 3;
    assert(TEST_BLOCKED()); /* the interface has no address */

    app_data.bind_id = 33;
    assert(TEST_BLOCKED()); /* out of range */

    /* The proxy goes first, while the proxies are enabled */
    app_data.proxy_id = 1;
    assert(TEST_BLOCKED());
    filter.conf_flags.proxy_enabled = TRUE;
    assert(!TEST_BLOCKED());
    app_data.proxy_id = 0;

    /* The loopback and LAN ones aren't checked */
    conn.is_loopback = TRUE;
    assert(!TEST_BLOCKED());
    conn.is_loopback = FALSE;
    conn.is_local_net = TRUE;
    assert(!TEST_BLOCKED());
    conn.is_local_net = FALSE;

    /* The unknown local address */
    conn.local_ip.v4 = 0;
    assert(TEST_BLOCKED());

    /* No IPv6 address */
    conn.isIPv6 = TRUE;
    conn.flow_ip6 = TRUE;
    assert(TEST_BLOCKED());

    filter.conf_flags.filter_enabled = FALSE;
    assert(!TEST_BLOCKED());

#undef TEST_BLOCKED
}

static void test_conf_bind_inbound(void)
{
    FORT_CONF conf = { .binds = { .ip4 = { [0] = 0x0A080002, [1] = 0xC0A80105 } } };
    FORT_CONF_CONN_FILTER filter = { .conf_flags = { .filter_enabled = TRUE }, .conf = &conf };
    FORT_APP_DATA app_data = { .bind_id = 1 };
    FORT_CONF_META_CONN conn = {
        .inbound = TRUE,
        .ip_proto = IpProto_TCP,
        .local_ip = { .v4 = 0x0A080002 },
    };

#define TEST_BLOCKED() fort_conf_conn_bind_blocked(&filter, &conn, app_data)

    assert(!TEST_BLOCKED()); /* to the interface's address */

    conn.ip_proto = IpProto_UDP;
    assert(!TEST_BLOCKED()); /* without Bind UDP too */

    app_data.bind_id = 2;
    assert(TEST_BLOCKED()); /* to another interface's one */
    assert(conn.act.blocked && conn.reason == FORT_CONN_REASON_BIND_BLOCKED);

    app_data.bind_id = 3;
    assert(TEST_BLOCKED()); /* the interface has no address */

    app_data.bind_id = 1;
    conn.local_ip.v4 = 0xE00000FB;
    assert(TEST_BLOCKED()); /* a multicast out of LAN */
    conn.is_local_net = TRUE;
    assert(!TEST_BLOCKED());
    conn.is_local_net = FALSE;
    conn.is_loopback = TRUE;
    assert(!TEST_BLOCKED());
    conn.is_loopback = FALSE;

    app_data.proxy_id = 1;
    filter.conf_flags.proxy_enabled = TRUE;
    assert(!TEST_BLOCKED()); /* the proxy goes first */

#undef TEST_BLOCKED
}

static void test_conf_bind_ip(void)
{
    const FORT_CONF conf = {
        .binds = { .udp_mask = TEST_ID_BIT(1), .ip4 = { [0] = 0x0A080002, [1] = 0xC0A80105 } },
    };
    FORT_CONF_CONN_FILTER filter = { .conf = &conf };
    FORT_APP_DATA app_data = { .bind_id = 1 };
    FORT_CONF_META_CONN conn = { .ip_proto = IpProto_TCP };
    ip_addr_t ip = { 0 };

#define TEST_BIND() fort_conf_conn_bind_ip(&filter, &conn, app_data, &ip)

    assert(TEST_BIND() && ip.v4 == 0x0A080002);

    conn.ip_proto = IpProto_UDP;
    assert(TEST_BIND());
    app_data.bind_id = 2;
    assert(!TEST_BIND()); /* without UDP */
    conn.ip_proto = IpProto_TCP;
    assert(TEST_BIND() && ip.v4 == 0xC0A80105);
    conn.ip_proto = IpProto_ICMP;
    assert(!TEST_BIND());

    conn.ip_proto = IpProto_TCP;
    conn.isIPv6 = TRUE;
    conn.flow_ip6 = TRUE;
    assert(!TEST_BIND()); /* no IPv6 address */
    conn.isIPv6 = FALSE;
    conn.flow_ip6 = FALSE;

    conn.is_local_net = TRUE;
    assert(!TEST_BIND());
    conn.is_local_net = FALSE;

    conn.inbound = TRUE;
    assert(!TEST_BIND());
    conn.inbound = FALSE;

    app_data.bind_id = 0;
    assert(!TEST_BIND());

    app_data.bind_id = 1;
    app_data.proxy_id = 1;
    assert(TEST_BIND());
    filter.conf_flags.proxy_enabled = TRUE;
    assert(!TEST_BIND()); /* the proxy goes first */

#undef TEST_BIND
}

static void tst_conf_main(void)
{
    test_conf_groups();
    test_conf_proxy_id_mask();
    test_conf_relay_port();
    test_conf_proxy_zoned();
    test_conf_loopback_app_decided();
    test_conf_unknown_app_proxy();
    test_conf_bind_blocked();
    test_conf_bind_inbound();
    test_conf_bind_ip();
    test_conf_rule_filter_path();
}
