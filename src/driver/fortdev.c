/* Fort Firewall Driver Device */

#include "fortdev.h"

#include "common/fortconf_valid.h"
#include "common/fortioctl.h"
#include "common/fortprov.h"

#include "fortcnf_conf.h"
#include "fortcnf_country.h"
#include "fortcnf_group.h"
#include "fortcnf_host.h"
#include "fortcnf_rule.h"
#include "fortcnf_zone.h"
#include "fortcout.h"
#include "fortdbg.h"
#include "fortps_file.h"
#include "fortscb.h"
#include "forttrace.h"
#include "fortutl.h"

static PFORT_DEVICE g_device = NULL;

typedef struct fort_device_control_arg
{
    PFORT_IRP_INFO irp_info;

    PVOID buffer;
    ULONG in_len;
    ULONG out_len;

    ULONG control_code;
} FORT_DEVICE_CONTROL_ARG, *PFORT_DEVICE_CONTROL_ARG;

FORT_API PFORT_DEVICE fort_device(void)
{
    return g_device;
}

/* The service is connected */
FORT_API BOOL fort_device_opened(void)
{
    return fort_device_flag(&g_device->conf, FORT_DEVICE_IS_OPENED) != 0;
}

FORT_API void fort_device_set(PFORT_DEVICE device)
{
    g_device = device;
}

static void fort_device_reauth(void)
{
    fort_callout_force_reauth();
}

static void fort_device_block_unlogged_pending(void)
{
    fort_pending_block_unlogged(&fort_device()->pending);
}

static void fort_device_reauth_queue(void)
{
    fort_worker_queue(&fort_device()->worker, FORT_WORKER_REAUTH);
}

static NTSTATUS fort_device_control_conf_changed(void)
{
    if (fort_device()->conf.ref != NULL) {
        fort_device_reauth_queue();
    }

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_device_create(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    FORT_CHECK_STACK(FORT_DEVICE_CREATE);

    NTSTATUS status = STATUS_SUCCESS;

    /* Device opened */
    const UINT32 flags = fort_device_flag_set(&fort_device()->conf, FORT_DEVICE_IS_OPENED, TRUE);
    if ((flags & FORT_DEVICE_IS_OPENED) != 0) {
        status = STATUS_SHARING_VIOLATION; /* Only one client may connect */
    }

    if (NT_SUCCESS(status)) {
        /* Clear buffer */
        fort_buffer_clear(&fort_device()->buffer);

        fort_device()->client_process_id = IoGetRequestorProcessId(irp);
    }

    fort_request_complete(irp, status);

    return status;
}

FORT_API NTSTATUS fort_device_close(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    FORT_CHECK_STACK(FORT_DEVICE_CLOSE);

    fort_request_complete(irp, STATUS_SUCCESS);

    return STATUS_SUCCESS;
}

FORT_API NTSTATUS fort_device_cleanup(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    FORT_CHECK_STACK(FORT_DEVICE_CLEANUP);

    /* Device closed */
    fort_device_flag_set(
            &fort_device()->conf, (FORT_DEVICE_IS_OPENED | FORT_DEVICE_IS_VALIDATED), FALSE);

    fort_device()->client_process_id = 0;

    /* Clear conf */
    {
        fort_conf_ref_set(&fort_device()->conf, NULL);

        const FORT_CONF_FLAGS conf_flags = fort_device_conf_flags(&fort_device()->conf);

        fort_conf_zones_set(&fort_device()->conf, NULL);
        fort_conf_rules_set(&fort_device()->conf, NULL);
        fort_conf_groups_set(&fort_device()->conf, NULL);
        fort_conf_countries_set(&fort_device()->conf, NULL);

        fort_shaper_speed_limits_set(&fort_device()->shaper, NULL);
        fort_shaper_conf_flags_update(&fort_device()->shaper, conf_flags);

        fort_callout_force_reauth();
    }

    /* Clear pending packets */
    fort_pending_clear(&fort_device()->pending);

    /* Clear buffer */
    fort_buffer_clear(&fort_device()->buffer);

    /* Clear the master's answers; a file's check cleared with the buffer is requested again */
    fort_pstree_procs_answers_clear(&fort_device()->ps_tree);

    fort_request_complete(irp, STATUS_SUCCESS);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_control_validate(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_VERSION conf_ver = dca->buffer;

    if (conf_ver->driver_version != DRIVER_VERSION)
        return STATUS_UNSUCCESSFUL;

    fort_device_flag_set(&fort_device()->conf, FORT_DEVICE_IS_VALIDATED, TRUE);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_control_setservices(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_SERVICE_INFO_LIST services = dca->buffer;
    const ULONG len = dca->in_len;

    if (len > sizeof(FORT_SERVICE_INFO_LIST)) {
        fort_pstree_update_services(&fort_device()->ps_tree, services,
                /*data_len=*/len - FORT_SERVICE_INFO_LIST_DATA_OFF);

        return STATUS_SUCCESS;
    }

    return STATUS_UNSUCCESSFUL;
}

inline static NTSTATUS fort_device_control_setconf_ref(
        PCFORT_CONF_IO conf_io, PFORT_CONF_REF conf_ref)
{
    PFORT_DEVICE_CONF device_conf = &fort_device()->conf;
    const BOOL was_null_conf = (device_conf->ref == NULL);

    fort_conf_periods_set(device_conf, &conf_io->periods);

    fort_conf_ref_set(device_conf, conf_ref);

    fort_shaper_conf_flags_update(&fort_device()->shaper, conf_io->conf.flags);

    /* Enumerate processes */
    if (was_null_conf) {
        fort_pstree_enum_processes(&fort_device()->ps_tree, /*log_start=*/TRUE);

        fort_device_flag_set(device_conf, FORT_DEVICE_PS_ENUMERATED, TRUE);
    }

    return fort_callout_force_reauth();
}

static NTSTATUS fort_device_control_setconf(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_IO conf_io = dca->buffer;
    const ULONG len = dca->in_len;

    if (fort_conf_io_valid(conf_io, len)) {
        PCFORT_CONF conf = &conf_io->conf;
        PFORT_CONF_REF conf_ref = fort_conf_ref_new(conf, len - FORT_CONF_IO_CONF_OFF);

        if (conf_ref == NULL) {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        return fort_device_control_setconf_ref(conf_io, conf_ref);
    }

    return STATUS_UNSUCCESSFUL;
}

static NTSTATUS fort_device_control_setflags(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_FLAGS in_conf_flags = dca->buffer;

    const FORT_CONF_FLAGS conf_flags = *in_conf_flags;

    fort_conf_ref_flags_set(&fort_device()->conf, conf_flags);

    fort_shaper_conf_flags_update(&fort_device()->shaper, conf_flags);

    return fort_callout_force_reauth();
}

static NTSTATUS fort_device_control_getlog(PFORT_DEVICE_CONTROL_ARG dca)
{
    PVOID out = dca->buffer;
    const ULONG out_len = dca->out_len;

    if (out_len < FORT_BUFFER_SIZE)
        return STATUS_BUFFER_TOO_SMALL;

    PFORT_IRP_INFO irp_info = dca->irp_info;

    return fort_buffer_xmove(&fort_device()->buffer, irp_info, out, out_len);
}

inline static NTSTATUS fort_device_control_app_conf(
        PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY app_entry, BOOL is_adding)
{
    if (is_adding) {
        if (app_entry->app_data.proxy_id != 0) {
            conf_ref->conf.proxy_apps = TRUE;
        }

        if (app_entry->app_data.bind_id != 0) {
            conf_ref->conf.bind_apps = TRUE;
            fort_device_flag_set(&fort_device()->conf, FORT_DEVICE_BIND_APPS, TRUE);
        }

        return fort_conf_ref_exe_add_entry(conf_ref, app_entry, /*locked=*/FALSE);
    } else {
        return fort_conf_ref_exe_del_entry(conf_ref, app_entry);
    }
}

static NTSTATUS fort_device_control_app(PFORT_DEVICE_CONTROL_ARG dca, BOOL is_adding)
{
    PCFORT_APP_ENTRY app_entry = dca->buffer;
    const ULONG len = dca->in_len;

    if (!fort_conf_app_entry_valid(app_entry, len))
        return STATUS_UNSUCCESSFUL;

    PFORT_CONF_REF conf_ref = fort_conf_ref_take(&fort_device()->conf);

    if (conf_ref == NULL)
        return STATUS_INVALID_PARAMETER;

    const NTSTATUS status = fort_device_control_app_conf(conf_ref, app_entry, is_adding);

    fort_conf_ref_put(&fort_device()->conf, conf_ref);

    if (NT_SUCCESS(status)) {
        /* Enumerate processes */
        if (app_entry->app_data.flags.kill_process) {
            fort_pstree_enum_processes(&fort_device()->ps_tree, /*log_start=*/FALSE);
        }

        fort_device_reauth_queue();
    }

    return status;
}

static NTSTATUS fort_device_control_addapp(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_app(dca, /*is_adding=*/TRUE);
}

static NTSTATUS fort_device_control_delapp(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_app(dca, /*is_adding=*/FALSE);
}

static NTSTATUS fort_device_control_setzones(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_ZONES zones = dca->buffer;
    const ULONG len = dca->in_len;

    if (!fort_conf_zones_valid(zones, len))
        return STATUS_UNSUCCESSFUL;

    PFORT_CONF_ZONES conf_zones = fort_conf_zones_new(zones, len);

    if (conf_zones == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    fort_conf_zones_set(&fort_device()->conf, conf_zones);

    /* The removed Zone's id can be reused */
    fort_host_ips_zones_keep(&fort_device()->host_ips, zones->mask);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setzoneflag(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_ZONE_FLAG zone_flag = dca->buffer;

    fort_conf_zone_flag_set(&fort_device()->conf, zone_flag);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_addhostips(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_HOST_IPS host_ips = dca->buffer;
    const ULONG len = dca->in_len;

    if (!fort_conf_host_ips_valid(host_ips, len))
        return STATUS_UNSUCCESSFUL;

    return fort_host_ips_add(&fort_device()->host_ips, host_ips);
}

static NTSTATUS fort_device_control_setcountries(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_COUNTRY_TABLE countries = dca->buffer;
    const ULONG len = dca->in_len;

    if (!fort_country_table_valid(countries, len))
        return STATUS_UNSUCCESSFUL;

    PFORT_COUNTRY_TABLE conf_countries = fort_conf_countries_new(countries, len);

    if (conf_countries == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    fort_conf_countries_set(&fort_device()->conf, conf_countries);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setrules(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_RULES rules = dca->buffer;
    const ULONG len = dca->in_len;

    PFORT_CONF_RULES conf_rules = NULL;

    if (len != 0) {
        if (!fort_conf_rules_valid(rules, len))
            return STATUS_UNSUCCESSFUL;

        conf_rules = fort_conf_rules_new(rules, len);

        if (conf_rules == NULL) {
            return STATUS_INSUFFICIENT_RESOURCES;
        }
    }

    fort_conf_rules_set(&fort_device()->conf, conf_rules);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setruleflag(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_RULE_FLAG rule_flag = dca->buffer;

    fort_conf_rule_flag_set(&fort_device()->conf, rule_flag);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setgroups(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_GROUPS groups = dca->buffer;

    PFORT_CONF_GROUPS conf_groups = fort_conf_groups_new(groups, sizeof(FORT_CONF_GROUPS));

    if (conf_groups == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    fort_conf_groups_set(&fort_device()->conf, conf_groups);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setgroupflags(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_GROUP_FLAGS group_flags = dca->buffer;

    fort_conf_group_flags_set(&fort_device()->conf, group_flags);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setperiods(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_PERIODS periods = dca->buffer;

    fort_conf_periods_set(&fort_device()->conf, periods);

    return fort_device_control_conf_changed();
}

static NTSTATUS fort_device_control_setspeedlimits(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_SPEED_LIMITS speed_limits = dca->buffer;

    fort_shaper_speed_limits_set(&fort_device()->shaper, speed_limits);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_control_setspeedlimitflags(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_CONF_SPEED_LIMIT_FLAGS limit_flags = dca->buffer;

    fort_shaper_speed_limit_flags_set(&fort_device()->shaper, limit_flags);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_control_getspeedlimitstatus(PFORT_DEVICE_CONTROL_ARG dca)
{
    PFORT_SPEED_LIMITS_STATUS limits_status = dca->buffer;
    const ULONG out_len = dca->out_len;

    if (out_len < sizeof(FORT_SPEED_LIMITS_STATUS))
        return STATUS_BUFFER_TOO_SMALL;

    fort_shaper_speed_limits_status(&fort_device()->shaper, limits_status);

    dca->irp_info->info = sizeof(FORT_SPEED_LIMITS_STATUS);

    return STATUS_SUCCESS;
}

/* The input buffer of the flows' ids, not empty */
static BOOL fort_device_control_flow_ids(
        PFORT_DEVICE_CONTROL_ARG dca, const UINT64 **flow_ids, UINT16 *count)
{
    const ULONG len = dca->in_len;

    if (len % sizeof(UINT64) != 0)
        return FALSE;

    const ULONG n = len / sizeof(UINT64);

    if (n == 0 || n > FORT_PENDING_FLOW_COUNT_MAX)
        return FALSE;

    *flow_ids = dca->buffer;
    *count = (UINT16) n;

    return TRUE;
}

typedef NTSTATUS fort_device_pending_flows_func(
        PFORT_PENDING pending, const UINT64 *flow_ids, UINT16 count);

static NTSTATUS fort_device_control_pending(
        PFORT_DEVICE_CONTROL_ARG dca, fort_device_pending_flows_func *flows_func)
{
    const UINT64 *flow_ids;
    UINT16 count;

    if (!fort_device_control_flow_ids(dca, &flow_ids, &count))
        return STATUS_UNSUCCESSFUL;

    return flows_func(&fort_device()->pending, flow_ids, count);
}

static NTSTATUS fort_device_control_blockpending(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_pending(dca, &fort_pending_block_flows);
}

static NTSTATUS fort_device_control_timeoutpending(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_pending(dca, &fort_pending_timeout_flows);
}

static NTSTATUS fort_device_control_reauthpending(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_pending(dca, &fort_pending_reauth_flows);
}

static NTSTATUS fort_device_control_allowpending(PFORT_DEVICE_CONTROL_ARG dca)
{
    return fort_device_control_pending(dca, &fort_pending_allow_flows);
}

static NTSTATUS fort_device_control_allowproc(PFORT_DEVICE_CONTROL_ARG dca)
{
    PCFORT_PROC_ALLOW proc_allow = dca->buffer;

    if (!fort_pstree_proc_allow(&fort_device()->ps_tree, proc_allow))
        return STATUS_NOT_FOUND;

    /* Reauthorize the process's pending connections */
    return fort_pending_complete_proc(&fort_device()->pending, proc_allow->process_id);
}

static NTSTATUS fort_device_control_getprocproxy(PFORT_DEVICE_CONTROL_ARG dca)
{
    PFORT_PROC_PROXY proc_proxy = dca->buffer;

    if (dca->out_len < sizeof(FORT_PROC_PROXY))
        return STATUS_BUFFER_TOO_SMALL;

#if defined(FORT_WIN7_COMPAT)
    proc_proxy->proxy_id = 0; /* no proxies */
#else
    proc_proxy->proxy_id = fort_callout_redir_proc_proxy_id(proc_proxy);
#endif

    dca->irp_info->info = sizeof(FORT_PROC_PROXY);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_control_setprocpublisher(PFORT_DEVICE_CONTROL_ARG dca)
{
    PFORT_PROC_PUBLISHER procs = dca->buffer;
    const ULONG len = dca->in_len;

    if (len == 0 || len % sizeof(FORT_PROC_PUBLISHER) != 0)
        return STATUS_UNSUCCESSFUL;

    /* The connections pended later find their processes' files checked */
    const UINT32 count = fort_pstree_procs_file_set(
            &fort_device()->ps_tree, procs, /*count=*/len / sizeof(FORT_PROC_PUBLISHER));

    return fort_pending_complete_procs_file(&fort_device()->pending, procs, count);
}

static_assert(FORT_CTL_INDEX_FROM_CODE(FORT_IOCTL_SETRULEFLAG) == FORT_IOCTL_INDEX_SETRULEFLAG,
        "Invalid FORT_CTL_INDEX_FROM_CODE()");

typedef NTSTATUS(FORT_DEVICE_CONTROL_PROCESS_FUNC)(PFORT_DEVICE_CONTROL_ARG dca);
typedef FORT_DEVICE_CONTROL_PROCESS_FUNC *PFORT_DEVICE_CONTROL_PROCESS_FUNC;

typedef struct fort_device_control_process
{
    ULONG in_len; /* the input's fixed size, 0 - checked by the handler */
    PFORT_DEVICE_CONTROL_PROCESS_FUNC func;
} FORT_DEVICE_CONTROL_PROCESS, *PFORT_DEVICE_CONTROL_PROCESS;

typedef const FORT_DEVICE_CONTROL_PROCESS *PCFORT_DEVICE_CONTROL_PROCESS;

static const FORT_DEVICE_CONTROL_PROCESS fortDeviceControlProcess_list[] = {
    [FORT_IOCTL_INDEX_VALIDATE] = { sizeof(FORT_CONF_VERSION), &fort_device_control_validate },
    [FORT_IOCTL_INDEX_SETSERVICES] = { 0, &fort_device_control_setservices },
    [FORT_IOCTL_INDEX_SETCONF] = { 0, &fort_device_control_setconf },
    [FORT_IOCTL_INDEX_SETFLAGS] = { sizeof(FORT_CONF_FLAGS), &fort_device_control_setflags },
    [FORT_IOCTL_INDEX_GETLOG] = { 0, &fort_device_control_getlog },
    [FORT_IOCTL_INDEX_ADDAPP] = { 0, &fort_device_control_addapp },
    [FORT_IOCTL_INDEX_DELAPP] = { 0, &fort_device_control_delapp },
    [FORT_IOCTL_INDEX_SETZONES] = { 0, &fort_device_control_setzones },
    [FORT_IOCTL_INDEX_SETZONEFLAG] = { sizeof(FORT_CONF_ZONE_FLAG),
            &fort_device_control_setzoneflag },
    [FORT_IOCTL_INDEX_SETRULES] = { 0, &fort_device_control_setrules },
    [FORT_IOCTL_INDEX_SETRULEFLAG] = { sizeof(FORT_CONF_RULE_FLAG),
            &fort_device_control_setruleflag },
    [FORT_IOCTL_INDEX_SETGROUPS] = { sizeof(FORT_CONF_GROUPS), &fort_device_control_setgroups },
    [FORT_IOCTL_INDEX_SETGROUPFLAGS] = { sizeof(FORT_CONF_GROUP_FLAGS),
            &fort_device_control_setgroupflags },
    [FORT_IOCTL_INDEX_SETSPEEDLIMITS] = { sizeof(FORT_CONF_SPEED_LIMITS),
            &fort_device_control_setspeedlimits },
    [FORT_IOCTL_INDEX_SETSPEEDLIMITFLAGS] = { sizeof(FORT_CONF_SPEED_LIMIT_FLAGS),
            &fort_device_control_setspeedlimitflags },
    [FORT_IOCTL_INDEX_GETSPEEDLIMITSTATUS] = { 0, &fort_device_control_getspeedlimitstatus },
    [FORT_IOCTL_INDEX_SETPERIODS] = { sizeof(FORT_CONF_PERIODS), &fort_device_control_setperiods },
    [FORT_IOCTL_INDEX_BLOCKPENDING] = { 0, &fort_device_control_blockpending },
    [FORT_IOCTL_INDEX_TIMEOUTPENDING] = { 0, &fort_device_control_timeoutpending },
    [FORT_IOCTL_INDEX_REAUTHPENDING] = { 0, &fort_device_control_reauthpending },
    [FORT_IOCTL_INDEX_ALLOWPENDING] = { 0, &fort_device_control_allowpending },
    [FORT_IOCTL_INDEX_ALLOWPROC] = { sizeof(FORT_PROC_ALLOW), &fort_device_control_allowproc },
    [FORT_IOCTL_INDEX_ADDHOSTIPS] = { 0, &fort_device_control_addhostips },
    [FORT_IOCTL_INDEX_SETCOUNTRIES] = { 0, &fort_device_control_setcountries },
    [FORT_IOCTL_INDEX_GETPROCPROXY] = { sizeof(FORT_PROC_PROXY),
            &fort_device_control_getprocproxy },
    [FORT_IOCTL_INDEX_SETPROCPUBLISHER] = { 0, &fort_device_control_setprocpublisher },
};

static_assert(FORT_ARRAY_SIZE(fortDeviceControlProcess_list) == FORT_IOCTL_INDEX_COUNT,
        "Invalid fortDeviceControlProcess_list size");

inline static BOOL fort_device_control_in_len_valid(
        PFORT_DEVICE_CONTROL_ARG dca, PCFORT_DEVICE_CONTROL_PROCESS dcp)
{
    return dcp->in_len == 0 || dca->in_len == dcp->in_len;
}

static NTSTATUS fort_device_control_process(PFORT_DEVICE_CONTROL_ARG dca)
{
    const DWORD control_index = FORT_CTL_INDEX_FROM_CODE(dca->control_code);

    if (control_index >= FORT_IOCTL_INDEX_COUNT)
        return STATUS_INVALID_PARAMETER;

    /* The handlers expect the SystemBuffer */
    if (METHOD_FROM_CTL_CODE(dca->control_code) != METHOD_BUFFERED)
        return STATUS_INVALID_PARAMETER;

    if (control_index != FORT_IOCTL_INDEX_VALIDATE
            && fort_device_flag(&fort_device()->conf, FORT_DEVICE_IS_VALIDATED) == 0)
        return STATUS_INVALID_DEVICE_REQUEST;

    PCFORT_DEVICE_CONTROL_PROCESS dcp = &fortDeviceControlProcess_list[control_index];

    if (!fort_device_control_in_len_valid(dca, dcp))
        return STATUS_UNSUCCESSFUL;

    return dcp->func(dca);
}

FORT_API NTSTATUS fort_device_control(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    FORT_CHECK_STACK(FORT_DEVICE_CONTROL);

    const PIO_STACK_LOCATION irp_stack = IoGetCurrentIrpStackLocation(irp);

    FORT_IRP_INFO irp_info = { .irp = irp };

    FORT_DEVICE_CONTROL_ARG dca = {
        .irp_info = &irp_info,

        .buffer = irp->AssociatedIrp.SystemBuffer,
        .in_len = irp_stack->Parameters.DeviceIoControl.InputBufferLength,
        .out_len = irp_stack->Parameters.DeviceIoControl.OutputBufferLength,

        .control_code = irp_stack->Parameters.DeviceIoControl.IoControlCode,
    };

    const NTSTATUS status = fort_device_control_process(&dca);

    if (!NT_SUCCESS(status) && status != FORT_STATUS_USER_ERROR) {
        LOG("Device Control: Error: %x\n", status);
        TRACE(FORT_DEVICE_DEVICE_CONTROL_ERROR, status, 0, 0);
    }

    if (status != STATUS_PENDING) {
        fort_request_complete_info(&irp_info, status);
    }

    return status;
}

FORT_API NTSTATUS fort_device_shutdown(PDEVICE_OBJECT device, PIRP irp)
{
    UNUSED(device);

    FORT_CHECK_STACK(FORT_DEVICE_SHUTDOWN);

    if (fort_device() != NULL) {
        /* The system doesn't unload the driver on shutdown, so the flows may stay */
        fort_stat_close_flows(&fort_device()->stat, /*wait_all=*/FALSE);
    }

    fort_request_complete(irp, STATUS_SUCCESS);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_device_register_provider(void)
{
    NTSTATUS status;

    const FORT_PROV_INIT_CONF init_conf = {
        .sublayer_weight = (UINT16) fort_reg_value(L"sublayerWeight", FORT_SUBLAYER_MAX_WEIGHT),
    };

    fort_prov_init(init_conf);

    HANDLE engine;
    status = fort_prov_trans_open(&engine);
    if (!NT_SUCCESS(status))
        return status;

    FORT_PROV_BOOT_CONF boot_conf = { .v = 0 };

    if (!fort_prov_get_boot_conf(engine, &boot_conf)) {
        // Default flags from Registry
        boot_conf.boot_filter = fort_reg_value(L"bootFilter", 0);
    }

    /* The classify checks the Conf flags before the first conf is set */
    const FORT_CONF_FLAGS conf_flags = {
        .boot_filter = boot_conf.boot_filter,
        .stealth_mode = boot_conf.stealth_mode,
        .filter_locals = boot_conf.filter_locals,
    };

    fort_device_conf_flags_set(&fort_device()->conf, conf_flags);

    BOOL unregistered; /* the device's provider flags aren't set yet */
    status = fort_prov_reregister(engine, boot_conf, &unregistered);

    status = fort_prov_trans_close(engine, status);

    if (NT_SUCCESS(status)) {
        const UINT32 prov_flags = fort_device_prov_flags_by_conf(&fort_device()->conf, conf_flags);

        fort_device_prov_flags_set(&fort_device()->conf, prov_flags);
    }

    return status;
}

FORT_API NTSTATUS fort_device_load(PVOID device_param)
{
    FORT_CHECK_STACK(FORT_DEVICE_LOAD);

    NTSTATUS status;

    PDEVICE_OBJECT device = device_param;

    KeInitializeMutex(&fort_device()->reauth_mutex, /*level=*/0);

    fort_worker_func_set(&fort_device()->worker, FORT_WORKER_REAUTH, &fort_device_reauth);
    fort_worker_func_set(
            &fort_device()->worker, FORT_WORKER_PENDING, &fort_device_block_unlogged_pending);

    fort_device_conf_open(&fort_device()->conf);
    fort_host_ips_open(&fort_device()->host_ips);
    fort_buffer_open(&fort_device()->buffer);
    fort_stat_open(&fort_device()->stat);
#if !defined(FORT_WIN7_COMPAT)
    fort_redirect_open(&fort_device()->redirect);
#endif
    fort_pending_open(&fort_device()->pending);
    fort_shaper_open(&fort_device()->shaper);
    fort_timer_open(
            &fort_device()->log_timer, FORT_LOG_TIMER_PERIOD, /*flags=*/0, &fort_callout_timer);
    fort_psname_open(&fort_device()->ps_names);
    fort_pstree_open(&fort_device()->ps_tree, &fort_device()->ps_names);

    /* The opened data must be closed on unload */
    fort_device_flag_set(&fort_device()->conf, FORT_DEVICE_IS_LOADED, TRUE);

    /* Register filters provider */
    status = fort_device_register_provider();
    if (!NT_SUCCESS(status))
        return status;

    /* Install callouts */
    status = fort_callout_install(device);
    if (!NT_SUCCESS(status))
        return status;

    /* Register worker */
    status = fort_worker_register(&fort_device()->worker);
    if (!NT_SUCCESS(status))
        return status;

    /* Register power state change callback */
    status = fort_syscb_power_register();
    if (!NT_SUCCESS(status))
        return status;

    /* Register system time change callback */
    status = fort_syscb_time_register();
    if (!NT_SUCCESS(status))
        return status;

    return STATUS_SUCCESS;
}

FORT_API void fort_device_unload(void)
{
    FORT_CHECK_STACK(FORT_DEVICE_UNLOAD);

    /* The device's data isn't opened on the device's creation error */
    if (fort_device_flag(&fort_device()->conf, FORT_DEVICE_IS_LOADED) == 0)
        return;

    /* Stop system notifiers */
    fort_syscb_power_unregister();
    fort_syscb_time_unregister();

    /* Stop worker threads before timers, because the worker's reauth may run the timer */
    fort_worker_unregister(&fort_device()->worker);

    /* Stop timers */
    fort_timer_close(&fort_device()->log_timer);

    /* Remove the flows' contexts to uninstall callouts */
    fort_stat_close_flows(&fort_device()->stat, /*wait_all=*/TRUE);

    /* Uninstall callouts before closing their data */
    fort_callout_remove();

    /* Stop process monitor */
    const BOOL ps_tree_closed = fort_pstree_close(&fort_device()->ps_tree);

    /* Stop packets shaper & pending */
    fort_shaper_close(&fort_device()->shaper);
    fort_pending_close(&fort_device()->pending);

#if !defined(FORT_WIN7_COMPAT)
    fort_redirect_close(&fort_device()->redirect);
#endif

    /* The process monitor still uses the names on its removal error */
    if (ps_tree_closed) {
        fort_psname_close(&fort_device()->ps_names);
    }

    fort_host_ips_close(&fort_device()->host_ips);

    /* Stop stat & buffer controllers */
    fort_stat_close(&fort_device()->stat);
    fort_buffer_close(&fort_device()->buffer);

    /* Unregister filters provider */
    if (fort_device_flag(&fort_device()->conf, FORT_DEVICE_BOOT_FILTER) == 0) {
        fort_prov_trans_unregister();
    }
}
