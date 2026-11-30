/* Fort Firewall Configuration: Countries */

#include "fortcnf_country.h"

FORT_API PFORT_COUNTRY_TABLE fort_conf_countries_new(PCFORT_COUNTRY_TABLE countries, ULONG len)
{
    return fort_conf_mem_alloc(countries, len);
}

FORT_API void fort_conf_countries_set(PFORT_DEVICE_CONF device_conf, PFORT_COUNTRY_TABLE countries)
{
    PFORT_COUNTRY_TABLE old_countries;

    KIRQL oldIrql = ExAcquireSpinLockExclusive(&device_conf->lock);
    {
        old_countries = device_conf->countries;
        device_conf->countries = countries;
    }
    ExReleaseSpinLockExclusive(&device_conf->lock, oldIrql);

    fort_conf_mem_free(old_countries);
}

FORT_API UINT16 fort_devconf_country_find(PFORT_DEVICE_CONF device_conf, PCFORT_CONF_META_CONN conn)
{
    UINT16 country = 0;

    KIRQL oldIrql = ExAcquireSpinLockShared(&device_conf->lock);
    PCFORT_COUNTRY_TABLE countries = device_conf->countries;
    if (countries != NULL) {
        country = fort_country_find(countries, &conn->remote_ip, conn->isIPv6);
    }
    ExReleaseSpinLockShared(&device_conf->lock, oldIrql);

    return country;
}
