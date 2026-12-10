#ifndef FORTDEV_H
#define FORTDEV_H

#include "fortdrv.h"

#include "fortbuf.h"
#include "fortcnf.h"
#include "fortcnf_host.h"
#include "fortcout_bind.h"
#include "fortcout_redir.h"
#include "fortpkt_pending.h"
#include "fortpkt_shaper.h"
#include "fortps.h"
#include "fortstat.h"
#include "forttmr.h"
#include "fortwrk.h"

typedef struct fort_device
{
    UINT32 client_process_id; /* the process which opened the device */

    PDEVICE_OBJECT device;

    PCALLBACK_OBJECT power_cb_obj;
    PVOID power_cb_reg;

    PCALLBACK_OBJECT systime_cb_obj;
    PVOID systime_cb_reg;

    KMUTEX reauth_mutex; /* serializes the reauths by the worker and the device's IRPs */

    FORT_DEVICE_CONF conf;
    FORT_HOST_IPS host_ips;
    FORT_BUFFER buffer;
    FORT_STAT stat;
    FORT_REDIRECT redirect;
    FORT_BIND bind;
    FORT_PENDING pending;
    FORT_SHAPER shaper;
    FORT_PSNAMES ps_names;
    FORT_PSTREE ps_tree;
    FORT_TIMER log_timer;
    FORT_WORKER worker;
} FORT_DEVICE, *PFORT_DEVICE;

#if defined(__cplusplus)
extern "C" {
#endif

FORT_API PFORT_DEVICE fort_device(void);

FORT_API BOOL fort_device_opened(void);

FORT_API void fort_device_set(PFORT_DEVICE device);

FORT_API NTSTATUS fort_device_create(PDEVICE_OBJECT device, PIRP irp);

FORT_API NTSTATUS fort_device_close(PDEVICE_OBJECT device, PIRP irp);

FORT_API NTSTATUS fort_device_cleanup(PDEVICE_OBJECT device, PIRP irp);

FORT_API NTSTATUS fort_device_control(PDEVICE_OBJECT device, PIRP irp);

FORT_API NTSTATUS fort_device_shutdown(PDEVICE_OBJECT device, PIRP irp);

FORT_API NTSTATUS fort_device_load(PVOID device_param);

FORT_API void fort_device_unload(void);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // FORTDEV_H
