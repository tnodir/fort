/* Fort Firewall Driver: Test: Configuration */

#include "test.h"

#include "../common/fortconf.h"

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

static void test_conf_proxy_locals(void)
{
    const FORT_CONF_PROXIES proxies = {
        .locals_mask = TEST_ID_BIT(1) | TEST_ID_BIT(32),
    };

#define TEST_LOCALS(id) fort_conf_proxy_locals(&proxies, (id))

    assert(!TEST_LOCALS(0)); /* no Proxy */
    assert(TEST_LOCALS(1));
    assert(!TEST_LOCALS(2));
    assert(TEST_LOCALS(32)); /* the last Proxy id */
    assert(!TEST_LOCALS(33)); /* out of range */
    assert(!TEST_LOCALS(255));

#undef TEST_LOCALS
}

static void test_conf_proxy_udp(void)
{
    const FORT_CONF_PROXIES proxies = {
        .locals_mask = TEST_ID_BIT(1),
        .udp_mask = TEST_ID_BIT(2) | TEST_ID_BIT(32),
    };

#define TEST_UDP(id) fort_conf_proxy_udp(&proxies, (id))

    assert(!TEST_UDP(0)); /* no Proxy */
    assert(!TEST_UDP(1)); /* the locals only */
    assert(TEST_UDP(2));
    assert(TEST_UDP(32)); /* the last Proxy id */
    assert(!TEST_UDP(33)); /* out of range */

#undef TEST_UDP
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

    conn.isIPv6 = TRUE;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1081);

    conn.ip_proto = IpProto_UDP;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1091);

    conn.isIPv6 = FALSE;
    assert(fort_conf_relay_port(relay_ports, &conn) == 1090);
}

static void tst_conf_main(void)
{
    test_conf_groups();
    test_conf_proxy_locals();
    test_conf_proxy_udp();
    test_conf_relay_port();
}
