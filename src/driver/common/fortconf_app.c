/* Fort Firewall Driver Configuration: Program's Search */

#include "fortconf_app.h"

#include "fort_wildmatch.h"
#include "fortcmnutl.h"

FORT_API BOOL fort_conf_app_exe_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    const UINT16 path_len = path->len;

    if (path_len != app_entry->path_len)
        return FALSE;

    return fort_mem_eql(path->buffer, app_entry->path, path_len);
}

static BOOL fort_conf_app_wild_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    return wildmatch(app_entry->path, path->buffer) == WM_MATCH;
}

static BOOL fort_conf_app_prefix_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    const UINT16 prefix_len = app_entry->path_len;

    if (prefix_len > path->len)
        return FALSE;

    return fort_mem_eql(path->buffer, app_entry->path, prefix_len);
}

typedef BOOL fort_conf_app_equal_func(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path);

typedef struct fort_conf_app_find_loop_opt
{
    UINT32 apps_off;
    UINT16 apps_n;
    fort_conf_app_equal_func *app_equal_func;
} FORT_CONF_APP_FIND_LOOP_OPT, *PFORT_CONF_APP_FIND_LOOP_OPT;

typedef const FORT_CONF_APP_FIND_LOOP_OPT *PCFORT_CONF_APP_FIND_LOOP_OPT;

static PCFORT_APP_ENTRY fort_conf_app_find_loop(
        PCFORT_CONF conf, PCFORT_APP_PATH path, PCFORT_CONF_APP_FIND_LOOP_OPT opt)
{
    UINT16 apps_n = opt->apps_n;

    if (apps_n == 0)
        return NULL;

    const char *app_entries = (const char *) (conf->data + opt->apps_off);

    fort_conf_app_equal_func *app_equal_func = opt->app_equal_func;

    do {
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) app_entries;

        if (app_equal_func(app_entry, path))
            return app_entry;

        app_entries += fort_conf_app_entry_size(app_entry);
    } while (--apps_n != 0);

    return NULL;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_entry_find_result(PCFORT_APP_ENTRY app_entry)
{
    FORT_CONF_APP_FIND_RESULT app = { 0 };

    if (app_entry != NULL) {
        app.data = app_entry->app_data;
        app.rule = fort_conf_app_entry_rule(app_entry);
    }

    return app;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_exe_find(
        PCFORT_CONF conf, PVOID context, PCFORT_APP_PATH path)
{
    UNUSED(context);

    const FORT_CONF_APP_FIND_LOOP_OPT opt = {
        .apps_off = conf->exe_apps_off,
        .apps_n = conf->exe_apps_n,
        .app_equal_func = fort_conf_app_exe_equal,
    };

    return fort_conf_app_entry_find_result(fort_conf_app_find_loop(conf, path, &opt));
}

inline static PCFORT_APP_ENTRY fort_conf_app_wild_find(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
    const FORT_CONF_APP_FIND_LOOP_OPT opt = {
        .apps_off = conf->wild_apps_off,
        .apps_n = conf->wild_apps_n,
        .app_equal_func = fort_conf_app_wild_equal,
    };

    return fort_conf_app_find_loop(conf, path, &opt);
}

typedef struct fort_conf_app_prefix_find_arg
{
    const UINT32 *app_offsets;
    const char *app_entries;
    PCWSTR path;

    int high; /* the last entry's index to search */
    UINT16 path_n; /* the path's chars to compare */

    /* Found entry */
    int index;
    UINT16 common_n;
    PCFORT_APP_ENTRY app_entry;
} FORT_CONF_APP_PREFIX_FIND_ARG, *PFORT_CONF_APP_PREFIX_FIND_ARG;

/* Find the greatest entry, which is not greater than the path's first path_n chars */
static BOOL fort_conf_app_prefix_find_entry(PFORT_CONF_APP_PREFIX_FIND_ARG pfa)
{
    BOOL res = FALSE;
    int low = 0;
    int high = pfa->high;

    while (low <= high) {
        const int mid = (low + high) / 2;
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) (pfa->app_entries + pfa->app_offsets[mid]);

        /* Compare the path's first path_n chars with the entry, as the UI sorts */
        FORT_STRING_CMP_ARG sca = {
            .s1 = pfa->path,
            .s2 = app_entry->path,
            .n1 = pfa->path_n,
            .n2 = app_entry->path_len / sizeof(WCHAR),
        };

        if (fort_string_cmp(&sca) < 0) {
            high = mid - 1;
        } else {
            low = mid + 1;

            pfa->index = mid;
            pfa->common_n = sca.common_n;
            pfa->app_entry = app_entry;
            res = TRUE;
        }
    }

    return res;
}

inline static PCFORT_APP_ENTRY fort_conf_app_prefix_find(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
    const UINT16 count = conf->prefix_apps_n;
    if (count == 0)
        return NULL;

    const UINT32 *app_offsets = (const UINT32 *) (conf->data + conf->prefix_apps_off);

    FORT_CONF_APP_PREFIX_FIND_ARG pfa = {
        .app_offsets = app_offsets,
        .app_entries = (const char *) (app_offsets + count + 1),
        .path = path->buffer,
        .high = count - 1,
        .path_n = path->len / sizeof(WCHAR),
    };

    while (fort_conf_app_prefix_find_entry(&pfa)) {
        /* The greatest prefix of the path is the longest one */
        if (pfa.common_n == pfa.app_entry->path_len / sizeof(WCHAR)) {
            return pfa.app_entry;
        }

        /* Shorter prefixes are prefixes of the common part too and are less than the entry */
        pfa.path_n = pfa.common_n;
        pfa.high = pfa.index - 1;
    }

    return NULL;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        fort_conf_app_exe_find_func *exe_find_func, PVOID exe_context)
{
    const FORT_CONF_APP_FIND_RESULT app = exe_find_func(conf, exe_context, path);
    if (app.data.flags.found != 0)
        return app;

    PCFORT_APP_ENTRY app_entry = fort_conf_app_wild_find(conf, path);
    if (app_entry == NULL) {
        app_entry = fort_conf_app_prefix_find(conf, path);
    }

    return fort_conf_app_entry_find_result(app_entry);
}

FORT_API BOOL fort_conf_app_file_checked(const FORT_APP_DATA app_data)
{
    return app_data.publisher_id != 0 || app_data.flags.check_file;
}

FORT_API BOOL fort_conf_app_file_needed(PCFORT_CONF conf, PFORT_APP_DATA app_data, BOOL inherited)
{
    if (app_data->flags.found == 0) {
        return conf->publisher_apps_n != 0;
    }

    if (inherited) {
        app_data->flags.check_file = FALSE;
    }

    if (!fort_conf_app_file_checked(*app_data))
        return FALSE;

    /* The blocked Program's mismatch is blocked too, unless asked */
    const BOOL blocked = (app_data->flags.blocked && !app_data->flags.ask);

    return !blocked || conf->flags.ask_to_connect;
}

static BOOL fort_conf_app_publisher_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    return app_entry->app_data.flags.prefix ? fort_conf_app_prefix_equal(app_entry, path)
                                            : fort_conf_app_wild_equal(app_entry, path);
}

/* The entries are sorted by publisher, the narrower paths first */
static PCFORT_APP_ENTRY fort_conf_app_publisher_apps_find(
        PCFORT_CONF conf, PCFORT_APP_PATH path, UINT16 publisher_id)
{
    const char *app_entries = (const char *) (conf->data + conf->publisher_apps_off);

    for (UINT16 apps_n = conf->publisher_apps_n; apps_n != 0; --apps_n) {
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) app_entries;

        const UINT16 entry_publisher_id = app_entry->app_data.publisher_id;
        if (entry_publisher_id > publisher_id)
            break;

        if (entry_publisher_id == publisher_id && fort_conf_app_publisher_equal(app_entry, path))
            return app_entry;

        app_entries += fort_conf_app_entry_size(app_entry);
    }

    return NULL;
}

static BOOL fort_conf_app_publisher_proxied_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    return app_entry->app_data.flags.proxy_id != 0
            && fort_conf_app_publisher_equal(app_entry, path);
}

FORT_API BOOL fort_conf_app_publisher_proxied(PCFORT_CONF conf, PCFORT_APP_PATH path)
{
    const FORT_CONF_APP_FIND_LOOP_OPT opt = {
        .apps_off = conf->publisher_apps_off,
        .apps_n = conf->publisher_apps_n,
        .app_equal_func = fort_conf_app_publisher_proxied_equal,
    };

    return fort_conf_app_find_loop(conf, path, &opt) != NULL;
}

FORT_API BOOL fort_conf_app_file_mismatch(
        const FORT_APP_DATA app_data, const FORT_APP_FILE file, PFORT_APP_FLAGS mismatch)
{
    /* The unverified file's publisher and change are unknown */
    if (file.unverified) {
        mismatch->file_unverified = (UINT32) fort_conf_app_file_checked(app_data);
        return mismatch->file_unverified;
    }

    const UINT16 app_publisher_id = app_data.publisher_id;

    if (app_publisher_id != 0 && app_publisher_id != file.publisher_id) {
        mismatch->publisher_mismatch = TRUE;
        return TRUE;
    }

    mismatch->file_changed = (UINT32) (file.changed && app_data.flags.check_file);
    return mismatch->file_changed;
}

/* The found path's Program of another publisher, with a changed or unverified file doesn't match */
inline static FORT_CONF_APP_FIND_RESULT fort_conf_app_file_check(
        const FORT_CONF_APP_FIND_RESULT app, const FORT_APP_FILE file)
{
    FORT_CONF_APP_FIND_RESULT mismatch = { 0 };

    if (!fort_conf_app_file_mismatch(app.data, file, &mismatch.data.flags))
        return app;

    return mismatch;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_file_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        const FORT_CONF_APP_FIND_RESULT app, const FORT_APP_FILE file)
{
    if (app.data.flags.found != 0) {
        return fort_conf_app_file_check(app, file);
    }

    const UINT16 publisher_id = file.publisher_id;
    if (publisher_id == 0)
        return app;

    return fort_conf_app_entry_find_result(
            fort_conf_app_publisher_apps_find(conf, path, publisher_id));
}
