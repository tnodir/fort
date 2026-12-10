/* Fort Firewall Configuration: Conf */

#include "fortcnf_conf.h"
#include "forttrace.h"

/* Synchronize with tommy_hashdyn_node! */
typedef struct fort_conf_exe_node
{
    struct fort_conf_exe_node *next;
    struct fort_conf_exe_node *prev;

    PFORT_APP_ENTRY app_entry; /* tommy_hashdyn_node::data */

    tommy_key_t path_hash; /* tommy_hashdyn_node::index */
} FORT_CONF_EXE_NODE, *PFORT_CONF_EXE_NODE;

typedef const FORT_CONF_EXE_NODE *PCFORT_CONF_EXE_NODE;

static int fort_conf_ref_exe_cmp(const void *path, const void *app_entry)
{
    return !fort_conf_app_exe_equal(app_entry, path);
}

static PFORT_CONF_EXE_NODE fort_conf_ref_exe_find_node(
        PFORT_CONF_REF conf_ref, PCFORT_APP_PATH path, tommy_key_t path_hash)
{
    return (PFORT_CONF_EXE_NODE) tommy_hashdyn_find(
            &conf_ref->exe_map, &fort_conf_ref_exe_cmp, path, path_hash);
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_exe_find(
        PCFORT_CONF conf, PVOID context, PCFORT_APP_PATH path)
{
    UNUSED(conf);

    PFORT_CONF_REF conf_ref = context;
    const tommy_key_t path_hash = (tommy_key_t) tommy_hash_u64(0, path->buffer, path->len);

    FORT_CONF_APP_FIND_RESULT app = { 0 };

    KIRQL oldIrql = ExAcquireSpinLockShared(&conf_ref->conf_lock);
    {
        PCFORT_CONF_EXE_NODE node = fort_conf_ref_exe_find_node(conf_ref, path, path_hash);

        if (node != NULL) {
            /* The entry with the Program's Network Filters is kept till the conf's deletion */
            app = fort_conf_app_entry_find_result(node->app_entry);
        }
    }
    ExReleaseSpinLockShared(&conf_ref->conf_lock, oldIrql);

    return app;
}

static void fort_conf_ref_exe_new_path(
        PFORT_CONF_REF conf_ref, PFORT_APP_ENTRY entry, tommy_key_t path_hash)
{
    PFORT_CONF conf = &conf_ref->conf;

    tommy_hashdyn_node *exe_node = tommy_list_tail(&conf_ref->free_nodes);

    if (exe_node != NULL) {
        tommy_list_remove_existing(&conf_ref->free_nodes, exe_node);
    } else {
        exe_node = tommy_arrayof_insert_tail(&conf_ref->exe_nodes);
    }

    tommy_hashdyn_insert(&conf_ref->exe_map, exe_node, entry, path_hash);

    ++conf->exe_apps_n;
}

static PFORT_APP_ENTRY fort_conf_ref_exe_alloc_entry(
        PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    const UINT16 path_len = path->len;
    const UINT32 rule_size = app_entry->rule_size;

    const UINT32 entry_size = FORT_CONF_APP_ENTRY_SIZE(path_len, rule_size);
    PFORT_APP_ENTRY entry = fort_pool_malloc(&conf_ref->pool_list, entry_size);

    if (entry == NULL)
        return NULL;

    entry->app_data = app_entry->app_data;
    entry->rule_size = rule_size;
    entry->path_len = path_len;

    /* Copy the path */
    {
        RtlCopyMemory(entry->path, path->buffer, path_len);
        entry->path[path_len / sizeof(WCHAR)] = L'\0';
    }

    /* Copy the Program's Network Filters */
    if (rule_size != 0) {
        RtlCopyMemory((PCHAR) entry + FORT_CONF_APP_ENTRY_RULE_OFF(path_len),
                fort_conf_app_entry_rule(app_entry), rule_size);
    }

    return entry;
}

static void fort_conf_ref_exe_free_entry(PFORT_CONF_REF conf_ref, PFORT_APP_ENTRY entry)
{
    /* The Program's Network Filters are checked without the lock: free them with the conf */
    if (entry->rule_size != 0)
        return;

    fort_pool_free(&conf_ref->pool_list, entry);
}

static NTSTATUS fort_conf_ref_exe_new_entry(PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY app_entry,
        PCFORT_APP_PATH path, tommy_key_t path_hash)
{
    PFORT_APP_ENTRY entry = fort_conf_ref_exe_alloc_entry(conf_ref, app_entry, path);

    if (entry == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;

    /* Add exe node */
    fort_conf_ref_exe_new_path(conf_ref, entry, path_hash);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_conf_ref_exe_replace_entry(PFORT_CONF_REF conf_ref, PFORT_CONF_EXE_NODE node,
        PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    PFORT_APP_ENTRY entry = node->app_entry;
    const UINT32 has_wildcard_app = entry->app_data.flags.has_wildcard_app;

    /* An entry's Network Filters are not changed in place */
    if (entry->rule_size != 0 || app_entry->rule_size != 0) {
        PFORT_APP_ENTRY new_entry = fort_conf_ref_exe_alloc_entry(conf_ref, app_entry, path);

        if (new_entry == NULL)
            return STATUS_INSUFFICIENT_RESOURCES;

        fort_conf_ref_exe_free_entry(conf_ref, entry);

        node->app_entry = entry = new_entry;
    }

    entry->app_data = app_entry->app_data;
    entry->app_data.flags.has_wildcard_app |= has_wildcard_app;

    return STATUS_SUCCESS;
}

static NTSTATUS fort_conf_ref_exe_add_path_locked(PFORT_CONF_REF conf_ref,
        PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path, tommy_key_t path_hash)
{
    /* The new processes take their files' identity */
    if (fort_conf_app_file_checked(app_entry->app_data)) {
        conf_ref->conf.file_checks = TRUE;
    }

    PFORT_CONF_EXE_NODE node = fort_conf_ref_exe_find_node(conf_ref, path, path_hash);

    if (node == NULL) {
        return fort_conf_ref_exe_new_entry(conf_ref, app_entry, path, path_hash);
    }

    if (app_entry->app_data.flags.is_new)
        return FORT_STATUS_USER_ERROR;

    return fort_conf_ref_exe_replace_entry(conf_ref, node, app_entry, path);
}

FORT_API NTSTATUS fort_conf_ref_exe_add_path(
        PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    const tommy_key_t path_hash = (tommy_key_t) tommy_hash_u64(0, path->buffer, path->len);
    NTSTATUS status;

    KIRQL oldIrql = ExAcquireSpinLockExclusive(&conf_ref->conf_lock);
    {
        status = fort_conf_ref_exe_add_path_locked(conf_ref, app_entry, path, path_hash);
    }
    ExReleaseSpinLockExclusive(&conf_ref->conf_lock, oldIrql);

    return status;
}

FORT_API NTSTATUS fort_conf_ref_exe_add_entry(
        PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY app_entry, BOOL locked)
{
    const FORT_APP_PATH path = {
        .len = app_entry->path_len,
        .buffer = app_entry->path,
    };

    if (locked) {
        const tommy_key_t path_hash = (tommy_key_t) tommy_hash_u64(0, path.buffer, path.len);

        return fort_conf_ref_exe_add_path_locked(conf_ref, app_entry, &path, path_hash);
    } else {
        return fort_conf_ref_exe_add_path(conf_ref, app_entry, &path);
    }
}

static void fort_conf_ref_exe_fill(PFORT_CONF_REF conf_ref, PCFORT_CONF conf)
{
    const char *app_entries = (const char *) (conf->data + conf->exe_apps_off);

    const int count = conf->exe_apps_n;

    tommy_arrayof_reserve(&conf_ref->exe_nodes, count);
    tommy_hashdyn_reserve(&conf_ref->exe_map, count);

    for (int i = 0; i < count; ++i) {
        PCFORT_APP_ENTRY entry = (PCFORT_APP_ENTRY) app_entries;

        fort_conf_ref_exe_add_entry(conf_ref, entry, TRUE);

        app_entries += fort_conf_app_entry_size(entry);
    }
}

static NTSTATUS fort_conf_ref_exe_del_path_locked(
        PFORT_CONF_REF conf_ref, PCFORT_APP_PATH path, tommy_key_t path_hash)
{
    PFORT_CONF_EXE_NODE node = fort_conf_ref_exe_find_node(conf_ref, path, path_hash);

    if (node == NULL)
        return STATUS_SUCCESS;

    PFORT_APP_ENTRY entry = node->app_entry;

    /* Keep the path listed by a wildcard app: the caller has to set the full conf */
    if (entry->app_data.flags.has_wildcard_app)
        return FORT_STATUS_USER_ERROR;

    /* Delete from conf */
    {
        PFORT_CONF conf = &conf_ref->conf;
        --conf->exe_apps_n;
    }

    /* Delete from pool */
    fort_conf_ref_exe_free_entry(conf_ref, entry);

    /* Delete from exe map */
    tommy_hashdyn_remove_existing(&conf_ref->exe_map, (tommy_hashdyn_node *) node);

    fort_tommy_list_insert_tail(&conf_ref->free_nodes, (tommy_node *) node);

    return STATUS_SUCCESS;
}

static NTSTATUS fort_conf_ref_exe_del_path(PFORT_CONF_REF conf_ref, PCFORT_APP_PATH path)
{
    const tommy_key_t path_hash = (tommy_key_t) tommy_hash_u64(0, path->buffer, path->len);
    NTSTATUS status;

    KIRQL oldIrql = ExAcquireSpinLockExclusive(&conf_ref->conf_lock);
    {
        status = fort_conf_ref_exe_del_path_locked(conf_ref, path, path_hash);
    }
    ExReleaseSpinLockExclusive(&conf_ref->conf_lock, oldIrql);

    return status;
}

FORT_API NTSTATUS fort_conf_ref_exe_del_entry(PFORT_CONF_REF conf_ref, PCFORT_APP_ENTRY entry)
{
    const FORT_APP_PATH path = {
        .len = entry->path_len,
        .buffer = entry->path,
    };

    return fort_conf_ref_exe_del_path(conf_ref, &path);
}

static void fort_conf_ref_init(PFORT_CONF_REF conf_ref)
{
    conf_ref->refcount = 0;

    fort_pool_list_init(&conf_ref->pool_list);
    tommy_list_init(&conf_ref->free_nodes);

    tommy_arrayof_init(&conf_ref->exe_nodes, sizeof(FORT_CONF_EXE_NODE));
    tommy_hashdyn_init(&conf_ref->exe_map);

    conf_ref->conf_lock = 0;
}

FORT_API PFORT_CONF_REF fort_conf_ref_new(PCFORT_CONF conf, ULONG len)
{
    const ULONG conf_len = FORT_CONF_DATA_OFF + conf->exe_apps_off;
    const ULONG ref_len = conf_len + offsetof(FORT_CONF_REF, conf);
    PFORT_CONF_REF conf_ref = tommy_malloc(ref_len);

    if (conf_ref != NULL) {
        RtlCopyMemory(&conf_ref->conf, conf, conf_len);

        /* The exe apps are counted on their filling */
        conf_ref->conf.exe_apps_n = 0;

        fort_conf_ref_init(conf_ref);
        fort_pool_init(&conf_ref->pool_list, len - conf_len);

        fort_conf_ref_exe_fill(conf_ref, conf);
    }

    return conf_ref;
}

static void fort_conf_ref_del(PFORT_CONF_REF conf_ref)
{
    fort_pool_done(&conf_ref->pool_list);

    tommy_hashdyn_done(&conf_ref->exe_map);
    tommy_arrayof_done(&conf_ref->exe_nodes);

    tommy_free(conf_ref);
}

static void fort_conf_ref_put_locked(PFORT_DEVICE_CONF device_conf, PFORT_CONF_REF conf_ref)
{
    const UINT32 refcount = --conf_ref->refcount;

    if (refcount == 0 && conf_ref != device_conf->ref) {
        fort_conf_ref_del(conf_ref);
    }
}

FORT_API void fort_conf_ref_put(PFORT_DEVICE_CONF device_conf, PFORT_CONF_REF conf_ref)
{
    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&device_conf->ref_lock, &lock_queue);
    {
        fort_conf_ref_put_locked(device_conf, conf_ref);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);
}

static PFORT_CONF_REF fort_conf_ref_take_locked(PFORT_DEVICE_CONF device_conf)
{
    PFORT_CONF_REF conf_ref = device_conf->ref;

    if (conf_ref != NULL) {
        ++conf_ref->refcount;
    }

    return conf_ref;
}

FORT_API PFORT_CONF_REF fort_conf_ref_take(PFORT_DEVICE_CONF device_conf)
{
    if (device_conf->ref == NULL)
        return NULL;

    PFORT_CONF_REF conf_ref;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&device_conf->ref_lock, &lock_queue);
    {
        conf_ref = fort_conf_ref_take_locked(device_conf);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    return conf_ref;
}

static void fort_device_flags_conf_copy(FORT_CONF_FLAGS *conf_flags, const UINT32 flags)
{
    RtlZeroMemory(conf_flags, sizeof(FORT_CONF_FLAGS));
    conf_flags->boot_filter = (flags & FORT_DEVICE_BOOT_FILTER) != 0;
    conf_flags->stealth_mode = (flags & FORT_DEVICE_STEALTH_MODE) != 0;
    conf_flags->filter_locals = (flags & FORT_DEVICE_FILTER_LOCALS) != 0;
    conf_flags->trace_events = (flags & FORT_DEVICE_TRACE_EVENTS) != 0;
}

static void fort_device_flags_conf_log_event(
        const FORT_CONF_FLAGS old_conf_flags, const FORT_CONF_FLAGS conf_flags)
{
    if (!conf_flags.trace_events)
        return;

    if (old_conf_flags.filter_enabled != conf_flags.filter_enabled) {
        TRACE(FORT_CONFIG_FILTER_OFF + conf_flags.filter_enabled, 0, 0, 0);
    }

    if (old_conf_flags.filter_mode != conf_flags.filter_mode) {
        TRACE(FORT_CONFIG_FILTER_MODE_AUTO_LEARN + conf_flags.filter_mode, 0, 0, 0);
    }
}

FORT_API void fort_conf_ref_set(PFORT_DEVICE_CONF device_conf, PFORT_CONF_REF conf_ref)
{
    FORT_CONF_FLAGS old_conf_flags;
    FORT_CONF_FLAGS conf_flags;
    FORT_CONF_RELAY_PORTS relay_ports = { 0 };

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&device_conf->ref_lock, &lock_queue);
    {
        /* Replace the old conf under the lock to not lose a concurrently set conf */
        const PFORT_CONF_REF old_conf_ref = fort_conf_ref_take_locked(device_conf);

        if (old_conf_ref != NULL) {
            old_conf_flags = old_conf_ref->conf.flags;
        } else {
            const UINT32 flags = fort_device_flags(device_conf);

            fort_device_flags_conf_copy(&old_conf_flags, flags);
        }

        device_conf->ref = conf_ref;

        if (conf_ref != NULL) {
            PFORT_CONF conf = &conf_ref->conf;

            conf_flags = conf->flags;
            relay_ports = conf->proxies.relay_ports;

            fort_device_flag_set(device_conf, FORT_DEVICE_TRACE_EVENTS, conf_flags.trace_events);
            fort_device_flag_set(
                    device_conf, FORT_DEVICE_FILTER_LOOPBACK, conf->proxies.loopback_mask != 0);
            fort_device_flag_set(device_conf, FORT_DEVICE_BIND_APPS, conf->bind_apps);
        } else {
            fort_device_flag_set(
                    device_conf, FORT_DEVICE_FILTER_LOOPBACK | FORT_DEVICE_BIND_APPS, FALSE);

            RtlZeroMemory((void *) &conf_flags, sizeof(FORT_CONF_FLAGS));
            conf_flags.boot_filter = old_conf_flags.boot_filter;
            conf_flags.stealth_mode = old_conf_flags.stealth_mode;
            conf_flags.filter_locals = old_conf_flags.filter_locals;
            conf_flags.trace_events = old_conf_flags.trace_events;
        }

        fort_device_conf_flags_set(device_conf, conf_flags);
        fort_device_relay_ports_set(device_conf, relay_ports);

        if (old_conf_ref != NULL) {
            fort_conf_ref_put_locked(device_conf, old_conf_ref);
        }
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    fort_device_flags_conf_log_event(old_conf_flags, conf_flags);
}

FORT_API void fort_conf_ref_flags_set(PFORT_DEVICE_CONF device_conf, FORT_CONF_FLAGS conf_flags)
{
    FORT_CONF_FLAGS old_conf_flags;

    KLOCK_QUEUE_HANDLE lock_queue;
    KeAcquireInStackQueuedSpinLock(&device_conf->ref_lock, &lock_queue);
    {
        PFORT_CONF_REF conf_ref = device_conf->ref;

        if (conf_ref != NULL) {
            PFORT_CONF conf = &conf_ref->conf;

            old_conf_flags = conf->flags;
            conf->flags = conf_flags;

            fort_device_flag_set(device_conf, FORT_DEVICE_TRACE_EVENTS, conf_flags.trace_events);
        } else {
            const UINT32 flags = fort_device_flags(device_conf);

            fort_device_flags_conf_copy(&old_conf_flags, flags);

            conf_flags = old_conf_flags;
        }

        fort_device_conf_flags_set(device_conf, conf_flags);
    }
    KeReleaseInStackQueuedSpinLock(&lock_queue);

    fort_device_flags_conf_log_event(old_conf_flags, conf_flags);
}
