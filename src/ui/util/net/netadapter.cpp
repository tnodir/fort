#include "netadapter.h"

#include <QLoggingCategory>

#include <algorithm>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2ipdef.h>

#include <iphlpapi.h>

#include <common/fortcmnutl.h>

#include "netutil.h"

namespace {

const QLoggingCategory LC("util.net.netAdapter");

struct RankedIp6
{
    int rank = 0; // less is better
    ip6_addr_t ip;
};

bool isIp4LinkLocal(quint32 ip)
{
    return (ip >> 16) == 0xA9FE; // 169.254.0.0/16
}

bool isIp6UniqueLocal(const IN6_ADDR &addr)
{
    return (addr.u.Byte[0] & 0xFE) == 0xFC; // fc00::/7
}

int ip6Rank(const IP_ADAPTER_UNICAST_ADDRESS &address, const IN6_ADDR &addr)
{
    const bool isTemporary = (address.SuffixOrigin == IpSuffixOriginRandom);

    return (isIp6UniqueLocal(addr) ? 2 : 0) + (isTemporary ? 1 : 0);
}

void addIp4(NetAdapter &adapter, const SOCKADDR *sa)
{
    const quint32 ip = ntohl(reinterpret_cast<const SOCKADDR_IN *>(sa)->sin_addr.s_addr);

    if (!isIp4LinkLocal(ip)) {
        adapter.ip4List.append(ip);
    }
}

void addIp6(QVector<RankedIp6> &ip6List, const IP_ADAPTER_UNICAST_ADDRESS &address)
{
    const IN6_ADDR &addr =
            reinterpret_cast<const SOCKADDR_IN6 *>(address.Address.lpSockaddr)->sin6_addr;

    if (IN6_IS_ADDR_LINKLOCAL(&addr))
        return;

    const QByteArrayView ipData(reinterpret_cast<const char *>(&addr), sizeof(ip6_addr_t));

    ip6List.append({ ip6Rank(address, addr), NetUtil::arrayViewToIp6(ipData) });
}

void fillAddresses(NetAdapter &adapter, const IP_ADAPTER_ADDRESSES &info)
{
    QVector<RankedIp6> ip6List;

    for (auto address = info.FirstUnicastAddress; address; address = address->Next) {
        if (address->DadState != IpDadStatePreferred)
            continue;

        const SOCKADDR *sa = address->Address.lpSockaddr;

        if (sa->sa_family == AF_INET) {
            addIp4(adapter, sa);
        } else if (sa->sa_family == AF_INET6) {
            addIp6(ip6List, *address);
        }
    }

    std::stable_sort(ip6List.begin(), ip6List.end(),
            [](const RankedIp6 &a, const RankedIp6 &b) { return a.rank < b.rank; });

    for (const RankedIp6 &ip6 : std::as_const(ip6List)) {
        adapter.ip6List.append(ip6.ip);
    }
}

bool loadAdaptersData(QByteArray &data)
{
    constexpr ULONG flags =
            GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;

    ULONG size = 16 * 1024;
    ULONG res;

    // The needed size may grow between the calls
    do {
        data.resize(size);

        res = GetAdaptersAddresses(AF_UNSPEC, flags, /*Reserved=*/nullptr,
                reinterpret_cast<IP_ADAPTER_ADDRESSES *>(data.data()), &size);
    } while (res == ERROR_BUFFER_OVERFLOW);

    if (res != NO_ERROR && res != ERROR_NO_DATA) {
        qCWarning(LC) << "Adapters error:" << res;
    }

    return res == NO_ERROR;
}

}

quint32 NetAdapter::selectIp4(quint32 currentIp) const
{
    return ip4List.contains(currentIp) ? currentIp : ip4List.value(0);
}

ip6_addr_t NetAdapter::selectIp6(const ip6_addr_t &currentIp) const
{
    const bool isCurrent = std::any_of(ip6List.cbegin(), ip6List.cend(),
            [&](const ip6_addr_t &ip) { return fort_ip6_cmp(&ip, &currentIp) == 0; });

    return isCurrent ? currentIp : ip6List.value(0, ip6_addr_t {});
}

NetAdapter NetAdapter::byGuid(const QVector<NetAdapter> &adapters, const QString &guid)
{
    const auto it =
            std::find_if(adapters.cbegin(), adapters.cend(), [&](const NetAdapter &adapter) {
                return adapter.guid.compare(guid, Qt::CaseInsensitive) == 0;
            });

    return (it != adapters.cend()) ? *it : NetAdapter();
}

QVector<NetAdapter> NetAdapter::systemAdapters()
{
    QVector<NetAdapter> adapters;

    QByteArray data;
    if (!loadAdaptersData(data))
        return adapters;

    for (auto info = reinterpret_cast<const IP_ADAPTER_ADDRESSES *>(data.constData()); info;
            info = info->Next) {
        if (info->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;

        NetAdapter adapter;
        adapter.guid = QString::fromLatin1(info->AdapterName);
        adapter.name = QString::fromWCharArray(info->FriendlyName);

        fillAddresses(adapter, *info);

        adapters.append(adapter);
    }

    return adapters;
}
