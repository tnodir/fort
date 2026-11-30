/* Fort Firewall Countries of IP Addresses */

#include "fortcountry.h"

#include <assert.h>
#include <stdlib.h>

#include "fortcmnutl.h"

static_assert(FORT_COUNTRY_TABLE_DATA_OFF == 2 * sizeof(UINT32),
        "FORT_COUNTRY_TABLE data offset mismatch");

/* The address's upper 64 bits in the host's byte order */
static UINT64 fort_country_ip6_start(const ip6_addr_t *ip)
{
    return _byteswap_uint64(ip->lo64);
}

FORT_API BOOL fort_country_table_valid(PCFORT_COUNTRY_TABLE table, UINT32 len)
{
    if (len < FORT_COUNTRY_TABLE_DATA_OFF)
        return FALSE;

    const UINT32 ip4_n = table->ip4_n;
    const UINT32 ip6_n = table->ip6_n;

    if (ip4_n > FORT_COUNTRY_RANGE_MAX || ip6_n > FORT_COUNTRY_RANGE_MAX)
        return FALSE;

    return len == FORT_COUNTRY_TABLE_SIZE(ip4_n, ip6_n);
}

FORT_API void fort_country_table_arrays(PCFORT_COUNTRY_TABLE table, PFORT_COUNTRY_ARRAYS arrays)
{
    arrays->ip6_starts = (UINT64 *) table->data;
    arrays->ip4_starts = (UINT32 *) (arrays->ip6_starts + table->ip6_n);
    arrays->ip6_codes = (UINT16 *) (arrays->ip4_starts + table->ip4_n);
    arrays->ip4_codes = arrays->ip6_codes + table->ip6_n;
}

FORT_API UINT16 fort_country_find(PCFORT_COUNTRY_TABLE table, const ip_addr_t *ip, BOOL isIPv6)
{
    FORT_COUNTRY_ARRAYS arrays;
    fort_country_table_arrays(table, &arrays);

    const int index = isIPv6
            ? fort_value_floor_index(arrays.ip6_starts, fort_country_ip6_start(&ip->v6),
                      table->ip6_n, sizeof(UINT64))
            : fort_value_floor_index(arrays.ip4_starts, ip->v4, table->ip4_n, sizeof(UINT32));

    if (index < 0)
        return FORT_COUNTRY_UNKNOWN;

    return isIPv6 ? arrays.ip6_codes[index] : arrays.ip4_codes[index];
}
