#ifndef FORTCOUNTRY_H
#define FORTCOUNTRY_H

#include "common.h"

/* ISO 3166-1 alpha-2 code: the numeric order is the alphabetical one */
#define FORT_COUNTRY_CODE(c1, c2) ((UINT16) (((c1) << 8) | (c2)))

#define FORT_COUNTRY_UNKNOWN FORT_COUNTRY_CODE('Z', 'Z')

#define FORT_COUNTRY_RANGE_MAX (2 * 1024 * 1024)

/* The ranges' starts are sorted, each range lasts till the next one's start: the gaps are filled
 * by the unknown country. An IPv6 range starts at its upper 64 bits. */
typedef struct fort_country_table
{
    UINT32 ip4_n;
    UINT32 ip6_n;

    /* UINT64 ip6_starts[ip6_n], UINT32 ip4_starts[ip4_n], UINT16 ip6_codes[ip6_n],
     * UINT16 ip4_codes[ip4_n] */
    char data[8];
} FORT_COUNTRY_TABLE, *PFORT_COUNTRY_TABLE;

typedef const FORT_COUNTRY_TABLE *PCFORT_COUNTRY_TABLE;

typedef struct fort_country_arrays
{
    UINT64 *ip6_starts;
    UINT32 *ip4_starts;
    UINT16 *ip6_codes;
    UINT16 *ip4_codes;
} FORT_COUNTRY_ARRAYS, *PFORT_COUNTRY_ARRAYS;

#define FORT_COUNTRY_TABLE_DATA_OFF offsetof(FORT_COUNTRY_TABLE, data)

#define FORT_COUNTRY_TABLE_SIZE(ip4_n, ip6_n)                                                      \
    (FORT_COUNTRY_TABLE_DATA_OFF + (ip4_n) * (sizeof(UINT32) + sizeof(UINT16))                     \
            + (ip6_n) * (sizeof(UINT64) + sizeof(UINT16)))

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API BOOL fort_country_table_valid(PCFORT_COUNTRY_TABLE table, UINT32 len);

/* The data's arrays by the table's counts: writable for the table's builder */
FORT_API void fort_country_table_arrays(PCFORT_COUNTRY_TABLE table, PFORT_COUNTRY_ARRAYS arrays);

FORT_API UINT16 fort_country_find(PCFORT_COUNTRY_TABLE table, const ip_addr_t *ip, BOOL isIPv6);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCOUNTRY_H
