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

inline static FORT_CONF_APP_FIND_RESULT fort_conf_app_unknown_result(PCFORT_CONF conf)
{
    const FORT_CONF_APP_FIND_RESULT app = {
        .data.flags.proxy_unset = TRUE,
        .data.proxy_id = conf->proxies.unknown_app_proxy_id,
    };

    return app;
}

typedef struct fort_conf_app_publisher_find_opt FORT_CONF_APP_PUBLISHER_FIND_OPT;
typedef const FORT_CONF_APP_PUBLISHER_FIND_OPT *PCFORT_CONF_APP_PUBLISHER_FIND_OPT;

typedef BOOL fort_conf_app_publisher_equal_func(
        PCFORT_APP_ENTRY app_entry, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt);

struct fort_conf_app_publisher_find_opt
{
    BOOL direct;
    UCHAR unknown_proxy_id;
    FORT_APP_FILE file; /* publisher ID 0 - of any publisher */
    PCFORT_APP_PATH path;
    fort_conf_app_publisher_equal_func *app_equal_func;
};

inline static BOOL fort_conf_app_publisher_id_equal(PCFORT_APP_ENTRY app_entry, UINT16 publisher_id)
{
    return publisher_id == 0 || app_entry->app_data.publisher_id == publisher_id;
}

/* The entries are sorted by publisher, the narrower paths first */
static PCFORT_APP_ENTRY fort_conf_app_publisher_find(
        PCFORT_CONF conf, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt)
{
    const UINT16 publisher_id = opt->file.publisher_id;

    const char *app_entries = (const char *) (conf->data + conf->publisher_apps_off);

    for (UINT16 apps_n = conf->publisher_apps_n; apps_n != 0; --apps_n) {
        PCFORT_APP_ENTRY app_entry = (PCFORT_APP_ENTRY) app_entries;

        if (publisher_id != 0 && app_entry->app_data.publisher_id > publisher_id)
            break;

        if (fort_conf_app_publisher_id_equal(app_entry, publisher_id)
                && opt->app_equal_func(app_entry, opt))
            return app_entry;

        app_entries += fort_conf_app_entry_size(app_entry);
    }

    return NULL;
}

/* The trusted publisher's entry has no Program, unlike a publisher's mask */
static BOOL fort_conf_app_publisher_trusted_equal(
        PCFORT_APP_ENTRY app_entry, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt)
{
    UNUSED(opt);

    return app_entry->app_data.app_id == 0;
}

inline static BOOL fort_conf_app_publisher_trusted(PCFORT_CONF conf, UINT16 publisher_id)
{
    if (publisher_id == 0)
        return FALSE;

    const FORT_CONF_APP_PUBLISHER_FIND_OPT opt = {
        .file.publisher_id = publisher_id,
        .app_equal_func = fort_conf_app_publisher_trusted_equal,
    };

    return fort_conf_app_publisher_find(conf, &opt) != NULL;
}

/* The trusted publisher's Program isn't asked, before its file's check too: the connection waits
 * for the check silently */
inline static void fort_conf_app_trust(PCFORT_CONF conf, PFORT_APP_DATA app_data)
{
    if (app_data->flags.trust_publisher
            && fort_conf_app_publisher_trusted(conf, app_data->publisher_id)) {
        app_data->flags.ask = FALSE;
    }
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        fort_conf_app_exe_find_func *exe_find_func, PVOID exe_context)
{
    FORT_CONF_APP_FIND_RESULT app = exe_find_func(conf, exe_context, path);
    if (app.data.flags.found != 0) {
        fort_conf_app_trust(conf, &app.data);
        return app;
    }

    PCFORT_APP_ENTRY app_entry = fort_conf_app_wild_find(conf, path);
    if (app_entry == NULL) {
        app_entry = fort_conf_app_prefix_find(conf, path);
    }

    return (app_entry != NULL) ? fort_conf_app_entry_find_result(app_entry)
                               : fort_conf_app_unknown_result(conf);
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

static BOOL fort_conf_app_publisher_path_equal(PCFORT_APP_ENTRY app_entry, PCFORT_APP_PATH path)
{
    return app_entry->app_data.flags.prefix ? fort_conf_app_prefix_equal(app_entry, path)
                                            : fort_conf_app_wild_equal(app_entry, path);
}

static BOOL fort_conf_app_publisher_file_equal(
        PCFORT_APP_ENTRY app_entry, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt)
{
    /* The trusted publisher's entry has no Program */
    if (opt->file.untrusted && app_entry->app_data.app_id == 0)
        return FALSE;

    return fort_conf_app_publisher_path_equal(app_entry, opt->path);
}

static BOOL fort_conf_app_publisher_mask_equal(
        PCFORT_APP_ENTRY app_entry, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt)
{
    return app_entry->app_data.app_id != 0
            && fort_conf_app_publisher_path_equal(app_entry, opt->path);
}

/* The Program without a Proxy keeps the direct connection */
inline static BOOL fort_conf_app_proxy_differs(
        const FORT_APP_DATA app_data, UCHAR unknown_proxy_id, BOOL direct)
{
    if (direct && app_data.proxy_id == 0)
        return FALSE;

    return app_data.proxy_id != unknown_proxy_id;
}

static BOOL fort_conf_app_publisher_proxy_equal(
        PCFORT_APP_ENTRY app_entry, PCFORT_CONF_APP_PUBLISHER_FIND_OPT opt)
{
    return fort_conf_app_proxy_differs(app_entry->app_data, opt->unknown_proxy_id, opt->direct)
            && fort_conf_app_publisher_path_equal(app_entry, opt->path);
}

FORT_API BOOL fort_conf_app_publisher_proxy_differs(
        PCFORT_CONF conf, PCFORT_APP_PATH path, BOOL direct)
{
    const FORT_CONF_APP_PUBLISHER_FIND_OPT opt = {
        .direct = direct,
        .unknown_proxy_id = conf->proxies.unknown_app_proxy_id,
        .path = path,
        .app_equal_func = fort_conf_app_publisher_proxy_equal,
    };

    return fort_conf_app_publisher_find(conf, &opt) != NULL;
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
        PCFORT_CONF conf, const FORT_CONF_APP_FIND_RESULT app, const FORT_APP_FILE file)
{
    FORT_CONF_APP_FIND_RESULT mismatch = fort_conf_app_unknown_result(conf);

    if (!fort_conf_app_file_mismatch(app.data, file, &mismatch.data.flags))
        return app;

    return mismatch;
}

/* The file under the publishers' masks is of another publisher or unverified */
inline static FORT_CONF_APP_FIND_RESULT fort_conf_app_publisher_mask_check(
        PCFORT_CONF conf, PCFORT_APP_PATH path, const FORT_APP_FILE file)
{
    const FORT_CONF_APP_PUBLISHER_FIND_OPT opt = {
        .path = path,
        .app_equal_func = fort_conf_app_publisher_mask_equal,
    };

    PCFORT_APP_ENTRY app_entry = fort_conf_app_publisher_find(conf, &opt);
    if (app_entry == NULL)
        return fort_conf_app_unknown_result(conf);

    return fort_conf_app_file_check(conf, fort_conf_app_entry_find_result(app_entry), file);
}

inline static FORT_CONF_APP_FIND_RESULT fort_conf_app_publisher_file_find(
        PCFORT_CONF conf, PCFORT_APP_PATH path, const FORT_APP_FILE file)
{
    const FORT_CONF_APP_PUBLISHER_FIND_OPT opt = {
        .file = file,
        .path = path,
        .app_equal_func = fort_conf_app_publisher_file_equal,
    };

    PCFORT_APP_ENTRY app_entry = (file.publisher_id != 0 && !file.unverified)
            ? fort_conf_app_publisher_find(conf, &opt)
            : NULL;

    if (app_entry == NULL) {
        return fort_conf_app_publisher_mask_check(conf, path, file);
    }

    FORT_CONF_APP_FIND_RESULT app = fort_conf_app_entry_find_result(app_entry);

    if (!file.untrusted) {
        fort_conf_app_trust(conf, &app.data);
    }

    return app;
}

FORT_API FORT_CONF_APP_FIND_RESULT fort_conf_app_file_find(PCFORT_CONF conf, PCFORT_APP_PATH path,
        const FORT_CONF_APP_FIND_RESULT app, const FORT_APP_FILE file)
{
    if (app.data.flags.found != 0) {
        return fort_conf_app_file_check(conf, app, file);
    }

    return fort_conf_app_publisher_file_find(conf, path, file);
}
