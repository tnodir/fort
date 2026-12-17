#ifndef FORTCNF_H
#define FORTCNF_H

#include "fortdrv.h"

#include "common/fortconf.h"
#include "common/fortcountry.h"
#include "fortpool.h"
#include "forttds.h"

#define FORT_SVCHOST_PREFIX L"\\svchost\\"
#define FORT_SVCHOST_PREFIX_SIZE                                                                   \
    (sizeof(FORT_SVCHOST_PREFIX) - sizeof(WCHAR)) /* skip terminating zero */

typedef struct fort_conf_ref
{
    UINT32 volatile refcount;

    FORT_POOL_LIST pool_list;
    tommy_list free_nodes;

    tommy_arrayof exe_nodes;
    tommy_hashdyn exe_map;

    EX_SPIN_LOCK conf_lock;

    FORT_CONF conf;
} FORT_CONF_REF, *PFORT_CONF_REF;

#define FORT_DEVICE_BOOT_FILTER   0x0001
#define FORT_DEVICE_STEALTH_MODE  0x0002
#define FORT_DEVICE_FILTER_LOCALS 0x0004
#define FORT_DEVICE_BOOT_CONF_MASK                                                                 \
    (FORT_DEVICE_BOOT_FILTER | FORT_DEVICE_FILTER_LOCALS | FORT_DEVICE_STEALTH_MODE)

#define FORT_DEVICE_PROVIDER         0x0008
#define FORT_DEVICE_FLOW_FILTERS     0x0010
#define FORT_DEVICE_REDIRECT_FILTERS 0x0020
#define FORT_DEVICE_CLOSURE_FILTERS  0x0040

/* The registered provider's state: its objects, their boot conf and the conf's filters */
#define FORT_DEVICE_PROV_MASK                                                                      \
    (FORT_DEVICE_BOOT_CONF_MASK | FORT_DEVICE_PROVIDER | FORT_DEVICE_FLOW_FILTERS                  \
            | FORT_DEVICE_REDIRECT_FILTERS | FORT_DEVICE_CLOSURE_FILTERS)

/* The conf's */
#define FORT_DEVICE_TRACE_EVENTS    0x0080
#define FORT_DEVICE_FILTER_LOOPBACK 0x0100
#define FORT_DEVICE_PROXY_USED      0x0200

/* The device's state */
#define FORT_DEVICE_IS_LOADED           0x0400
#define FORT_DEVICE_IS_OPENED           0x0800
#define FORT_DEVICE_IS_VALIDATED        0x1000
#define FORT_DEVICE_POWER_OFF           0x2000
#define FORT_DEVICE_SHUTDOWN_REGISTERED 0x4000
#define FORT_DEVICE_PS_ENUMERATED       0x8000

typedef struct fort_device_conf
{
    UINT16 volatile flags;

    FORT_CONF_RULES_GLOB volatile rules_glob; /* the unlocked hint of the rules->glob */

    FORT_CONF_FLAGS volatile conf_flags;
    FORT_CONF_RELAY_PORTS volatile relay_ports; /* the conf's ones for the loopback check */
    PFORT_CONF_REF volatile ref;
    KSPIN_LOCK ref_lock;

    UINT64 active_periods_mask; /* the Rules' active Time Periods */

    PFORT_CONF_ZONES zones;
    PFORT_CONF_RULES rules;
    PFORT_CONF_GROUPS groups;
    PFORT_COUNTRY_TABLE countries;

    EX_SPIN_LOCK lock;
} FORT_DEVICE_CONF, *PFORT_DEVICE_CONF;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API PVOID fort_conf_mem_alloc(const void *src, ULONG len);

FORT_API void fort_conf_mem_free(PVOID p);

FORT_API void fort_device_conf_open(PFORT_DEVICE_CONF device_conf);

FORT_API UINT16 fort_device_flag_set(PFORT_DEVICE_CONF device_conf, UINT16 flag, BOOL on);

FORT_API UINT16 fort_device_flags(PFORT_DEVICE_CONF device_conf);

FORT_API UINT16 fort_device_flag(PFORT_DEVICE_CONF device_conf, UINT16 flag);

FORT_API UINT16 fort_device_prov_flags_by_conf(
        PFORT_DEVICE_CONF device_conf, const FORT_CONF_FLAGS conf_flags);

FORT_API void fort_device_prov_flags_set(PFORT_DEVICE_CONF device_conf, UINT16 prov_flags);

FORT_API FORT_CONF_FLAGS fort_device_conf_flags(PFORT_DEVICE_CONF device_conf);

FORT_API void fort_device_conf_flags_set(PFORT_DEVICE_CONF device_conf, FORT_CONF_FLAGS conf_flags);

FORT_API FORT_CONF_RELAY_PORTS fort_device_relay_ports(PFORT_DEVICE_CONF device_conf);

FORT_API void fort_device_relay_ports_set(
        PFORT_DEVICE_CONF device_conf, FORT_CONF_RELAY_PORTS relay_ports);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTCNF_H
