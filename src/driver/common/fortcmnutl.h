#ifndef FORTCMNUTL_H
#define FORTCMNUTL_H

#include "common.h"

typedef struct fort_string_cmp_arg
{
    PCWSTR s1;
    PCWSTR s2;
    UINT16 n1;
    UINT16 n2;

    UINT16 common_n; /* the common prefix's length */
} FORT_STRING_CMP_ARG, *PFORT_STRING_CMP_ARG;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API int fort_bit_scan_forward(ULONG mask);

/* The value of the UINT8, UINT16, UINT32 or UINT64 array by its size */
inline static UINT64 fort_value_at(const void *arr, int index, UCHAR value_size)
{
    switch (value_size) {
    case sizeof(UINT8):
        return ((const UINT8 *) arr)[index];
    case sizeof(UINT16):
        return ((const UINT16 *) arr)[index];
    case sizeof(UINT32):
        return ((const UINT32 *) arr)[index];
    default:
        return ((const UINT64 *) arr)[index];
    }
}

/* The index of the sorted array's greatest value not greater than the value, -1 if none */
FORT_API int fort_value_floor_index(const void *arr, UINT64 value, UINT32 count, UCHAR value_size);

FORT_API int fort_mem_cmp(const void *p1, const void *p2, UINT32 len);

#define fort_ip6_cmp(l, r) fort_mem_cmp(l, r, sizeof(ip6_addr_t))

FORT_API BOOL fort_mem_eql(const void *p1, const void *p2, UINT32 len);

/* Compare by UTF-16 code units (as QString) and set the common prefix's length */
FORT_API int fort_string_cmp(PFORT_STRING_CMP_ARG sca);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCMNUTL_H
