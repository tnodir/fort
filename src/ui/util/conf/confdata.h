#ifndef CONFDATA_H
#define CONFDATA_H

#include <QByteArray>
#include <QObject>
#include <QStringList>

#include <conf/inioptions.h>
#include <util/service/serviceinfo.h>

#include "appparseoptions.h"
#include "conf_types.h"

class ActionRange;
class AreaRange;
class CountryRange;
class DirRange;
class FirewallConf;
class HostRange;
class IpVerRange;
class OptionRange;
class PathRange;
class PortRange;
class ProfileRange;
class ProtoRange;
class ValueRange;
class ZonesRange;

struct ParseAddressGroupsArgs
{
    addrranges_arr_t addressRanges;
    longs_arr_t addressGroupOffsets;
};

// The driver's conf values not kept in the conf
struct ConfDriverState
{
    bool isService = false; // the driver's client is the Service

    IniOptions::FileChangeAskMode fileChangeAskMode = IniOptions::FileChangeAskPublisher;

    FORT_CONF_PROXIES proxies = {};
    FORT_CONF_BINDS binds = {};

    quint64 activePeriodsMask = 0;

    QStringList dnsHttp3Ips; // the DNS Forwarder's HTTP/3 servers: their QUIC is the System's
};

struct WriteConfArgs
{
    const FirewallConf &conf;
    const ConfDriverState &state;
    const IpRange &dnsHttp3Range;

    ParseAddressGroupsArgs ad;
};

class ConfData
{
public:
    explicit ConfData(void *data);

    char *data() const { return m_data; }
    char *base() const { return m_base; }

    quint32 dataOffset() const { return m_data - m_base; }
    void resetBase() { m_base = m_data; }

    void writeConf(const WriteConfArgs &wca, AppParseOptions &opt);
    void writeConfFlags(const FirewallConf &conf, const ConfDriverState &state);

    void writeAddressRanges(const addrranges_arr_t &addressRanges);
    void writeAddressRange(const AddressRange &addressRange);

    void writeAddressList(const IpRange &ipRange);
    void writeIpRange(const IpRange &ipRange, bool isIPv6 = false);

    void writePortRange(const PortRange &portRange);
    void writeProtoRange(const ProtoRange &protoRange);
    void writeIpVerRange(const IpVerRange &ipVerRange);
    void writeDirRange(const DirRange &dirRange);
    void writeZonesRange(const ZonesRange &zonesRange);
    void writeAreaRange(const AreaRange &areaRange);
    void writeProfileRange(const ProfileRange &profileRange);
    void writeActionRange(const ActionRange &actionRange);
    void writeOptionRange(const OptionRange &optionRange);
    void writeHostRange(const HostRange &hostRange);
    void writeCountryRange(const CountryRange &countryRange);
    void writePathRange(const PathRange &pathRange);

    void writeApps(const appdata_map_t &appsMap, bool useHeader = false);
    void writePublisherApps(const publisher_appdata_map_t &appsMap);

    static quint32 writeAppEntry(
            char *p, const QString &kernelPath, const AppEntryData &appEntryData);

    static quint32 migrateZoneDataSize(const QByteArray &zoneData);
    void migrateZoneData(const QByteArray &zoneData);

    void writeBytes(const bytes_arr_t &array);
    void writeShorts(const shorts_arr_t &array);
    void writeLongs(const longs_arr_t &array);
    void writeLongLongs(const longlongs_arr_t &array);
    void writeIp6Array(const ip6_arr_t &array);
    void writeData(void const *src, int elemCount, uint elemSize);
    void writeChars(const chars_arr_t &array);
    void writeArray(const QByteArray &array);
    void writeString(const QString &s);

protected:
    char *m_data = nullptr;
    char *m_base = nullptr;
};

#endif // CONFDATA_H
