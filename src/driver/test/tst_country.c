/* Fort Firewall Driver: Test: Countries of IP Addresses */

#include "test.h"

#include "../common/fortcountry.h"

#define TEST_IP4_N 4
#define TEST_IP6_N 2

#define TEST_CC_AU FORT_COUNTRY_CODE('A', 'U')
#define TEST_CC_CN FORT_COUNTRY_CODE('C', 'N')
#define TEST_CC_US FORT_COUNTRY_CODE('U', 'S')

typedef struct test_country_table
{
    UINT32 ip4_n;
    UINT32 ip6_n;
    UINT64 ip6_starts[TEST_IP6_N];
    UINT32 ip4_starts[TEST_IP4_N];
    UINT16 ip6_codes[TEST_IP6_N];
    UINT16 ip4_codes[TEST_IP4_N];
} TEST_COUNTRY_TABLE;

/* Without the struct's tail padding */
static_assert(offsetof(TEST_COUNTRY_TABLE, ip4_codes) + TEST_IP4_N * sizeof(UINT16)
                == FORT_COUNTRY_TABLE_SIZE(TEST_IP4_N, TEST_IP6_N),
        "TEST_COUNTRY_TABLE size mismatch");

static const TEST_COUNTRY_TABLE test_country_table = {
    .ip4_n = TEST_IP4_N,
    .ip6_n = TEST_IP6_N,
    .ip6_starts = { 0x2001055000000000, 0x2001055000001000 },
    .ip4_starts = { 0x01000000, 0x01000100, 0x02000000, 0xFFFFFF00 },
    .ip6_codes = { TEST_CC_US, TEST_CC_AU },
    .ip4_codes = { TEST_CC_AU, TEST_CC_CN, FORT_COUNTRY_UNKNOWN, TEST_CC_US },
};

static UINT16 test_country_ip4(PCFORT_COUNTRY_TABLE table, UINT32 ip4)
{
    const ip_addr_t ip = { .v4 = ip4 };

    return fort_country_find(table, &ip, /*isIPv6=*/FALSE);
}

/* The address's upper 64 bits, the lower ones are filled by the given byte */
static UINT16 test_country_ip6(PCFORT_COUNTRY_TABLE table, UINT64 hi, UCHAR lo_byte)
{
    ip_addr_t ip;

    for (int i = 0; i < 8; ++i) {
        ip.v6.data[i] = (char) (hi >> (56 - i * 8));
        ip.v6.data[8 + i] = (char) lo_byte;
    }

    return fort_country_find(table, &ip, /*isIPv6=*/TRUE);
}

static void test_country_find_ip4(void)
{
    PCFORT_COUNTRY_TABLE table = (PCFORT_COUNTRY_TABLE) &test_country_table;

    /* Before the first range */
    assert(test_country_ip4(table, 0) == FORT_COUNTRY_UNKNOWN);
    assert(test_country_ip4(table, 0x00FFFFFF) == FORT_COUNTRY_UNKNOWN);

    /* A range's start, inside it and its end */
    assert(test_country_ip4(table, 0x01000000) == TEST_CC_AU);
    assert(test_country_ip4(table, 0x01000080) == TEST_CC_AU);
    assert(test_country_ip4(table, 0x010000FF) == TEST_CC_AU);
    assert(test_country_ip4(table, 0x01000100) == TEST_CC_CN);

    /* A gap */
    assert(test_country_ip4(table, 0x02000000) == FORT_COUNTRY_UNKNOWN);

    /* The last range lasts till the end */
    assert(test_country_ip4(table, 0xFFFFFF00) == TEST_CC_US);
    assert(test_country_ip4(table, 0xFFFFFFFF) == TEST_CC_US);

    printf("test_country_find_ip4: OK\n");
}

static void test_country_find_ip6(void)
{
    PCFORT_COUNTRY_TABLE table = (PCFORT_COUNTRY_TABLE) &test_country_table;

    /* The upper 64 bits are compared as a number */
    assert(test_country_ip6(table, 0x2001054FFFFFFFFF, 0xFF) == FORT_COUNTRY_UNKNOWN);
    assert(test_country_ip6(table, 0x2001055000000000, 0) == TEST_CC_US);
    assert(test_country_ip6(table, 0x2001055000000FFF, 0xFF) == TEST_CC_US);
    assert(test_country_ip6(table, 0x2001055000001000, 0) == TEST_CC_AU);
    assert(test_country_ip6(table, 0xFFFFFFFFFFFFFFFF, 0xFF) == TEST_CC_AU);

    /* The IPv4 ranges aren't used */
    assert(test_country_ip6(table, 0x01000000, 0) == FORT_COUNTRY_UNKNOWN);

    printf("test_country_find_ip6: OK\n");
}

static void test_country_find_empty(void)
{
    const FORT_COUNTRY_TABLE table = { 0 };

    assert(test_country_ip4(&table, 0x01000000) == FORT_COUNTRY_UNKNOWN);
    assert(test_country_ip6(&table, 0x2001055000000000, 0) == FORT_COUNTRY_UNKNOWN);

    printf("test_country_find_empty: OK\n");
}

static void tst_country_main(void)
{
    test_country_find_ip4();
    test_country_find_ip6();
    test_country_find_empty();
}
