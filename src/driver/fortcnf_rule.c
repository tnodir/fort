/* Fort Firewall Configuration: Rules */

#include "fortcnf_rule.h"

FORT_API PFORT_CONF_RULES fort_conf_rules_new(PCFORT_CONF_RULES rules, ULONG len)
{
    return fort_conf_mem_alloc(rules, len);
}

FORT_API void fort_conf_rules_set(PFORT_DEVICE_CONF device_conf, PFORT_CONF_RULES rules)
{
    PFORT_CONF_RULES old_rules;

    KIRQL oldIrql = ExAcquireSpinLockExclusive(&device_conf->lock);
    {
        old_rules = device_conf->rules;
        device_conf->rules = rules;

        if (rules != NULL) {
            device_conf->rules_glob = rules->glob;
        } else {
            const FORT_CONF_RULES_GLOB rules_glob = { 0 };
            device_conf->rules_glob = rules_glob;
        }
    }
    ExReleaseSpinLockExclusive(&device_conf->lock, oldIrql);

    fort_conf_mem_free(old_rules);
}

inline static void fort_conf_rule_flag_set_locked(
        PFORT_CONF_RULES rules, PCFORT_CONF_RULE_FLAG rule_flag)
{
    const FORT_CONF_RULES_RT rules_rt =
            fort_conf_rules_rt_make(rules, /*zones=*/NULL, /*active_periods_mask=*/0);

    if (!fort_conf_rules_rt_rule_exists(&rules_rt, rule_flag->rule_id))
        return;

    PFORT_CONF_RULE rule = fort_conf_rules_rt_rule(&rules_rt, rule_flag->rule_id);

    rule->enabled = rule_flag->enabled;
}

FORT_API void fort_conf_rule_flag_set(
        PFORT_DEVICE_CONF device_conf, PCFORT_CONF_RULE_FLAG rule_flag)
{
    KIRQL oldIrql = ExAcquireSpinLockExclusive(&device_conf->lock);
    PFORT_CONF_RULES rules = device_conf->rules;
    if (rules != NULL) {
        fort_conf_rule_flag_set_locked(rules, rule_flag);
    }
    ExReleaseSpinLockExclusive(&device_conf->lock, oldIrql);
}

FORT_API void fort_conf_periods_set(PFORT_DEVICE_CONF device_conf, PCFORT_CONF_PERIODS periods)
{
    KIRQL oldIrql = ExAcquireSpinLockExclusive(&device_conf->lock);
    {
        device_conf->active_periods_mask = periods->active_mask;
    }
    ExReleaseSpinLockExclusive(&device_conf->lock, oldIrql);
}

FORT_API FORT_CONF_RULES_RT fort_devconf_rules_rt_make(
        PFORT_DEVICE_CONF device_conf, PCFORT_CONF_RULES rules)
{
    return fort_conf_rules_rt_make(rules, device_conf->zones, device_conf->active_periods_mask);
}

FORT_API BOOL fort_devconf_app_rule_conn_filtered(
        PFORT_DEVICE_CONF device_conf, PFORT_CONF_META_CONN conn, PCFORT_CONF_RULE rule)
{
    FORT_CONF_RULES_RT rules_rt = { 0 };

    /* The rule without a set doesn't look up the Rules: don't lock */
    if (rule->set_count == 0) {
        return fort_conf_app_rule_conn_filtered(&rules_rt, conn, rule);
    }

    KIRQL oldIrql = ExAcquireSpinLockShared(&device_conf->lock);
    PCFORT_CONF_RULES rules = device_conf->rules;
    if (rules != NULL) {
        rules_rt = fort_devconf_rules_rt_make(device_conf, rules);
    }
    const BOOL res = fort_conf_app_rule_conn_filtered(&rules_rt, conn, rule);
    ExReleaseSpinLockShared(&device_conf->lock, oldIrql);

    return res;
}

FORT_API UINT16 fort_devconf_rules_glob_conn_filtered(
        PFORT_DEVICE_CONF device_conf, PFORT_CONF_META_CONN conn, BOOL is_post)
{
    /* The unlocked hint: don't lock without the Global Rule */
    const FORT_CONF_RULES_GLOB rules_glob = device_conf->rules_glob;
    if (fort_conf_rules_glob_rule_id(rules_glob, is_post) == 0)
        return 0;

    UINT16 rule_id = 0;

    /* The Rules may be replaced since the hint: take the Global Rule's id under the lock */
    KIRQL oldIrql = ExAcquireSpinLockShared(&device_conf->lock);
    PCFORT_CONF_RULES rules = device_conf->rules;
    if (rules != NULL) {
        const FORT_CONF_RULES_RT rules_rt = fort_devconf_rules_rt_make(device_conf, rules);

        rule_id = fort_conf_rules_glob_conn_filtered(&rules_rt, conn, is_post);
    }
    ExReleaseSpinLockShared(&device_conf->lock, oldIrql);

    return rule_id;
}
