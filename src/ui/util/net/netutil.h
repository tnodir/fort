#ifndef NETUTIL_H
#define NETUTIL_H

#include <QObject>
#include <QString>

#include <common/common_types.h>

class QHostAddress;

class NetUtil
{
public:
    enum ProtocolType : quint8 {
        ProtoAny = 0,
        ProtoTcp = 6,
        ProtoUdp = 17,
    };

    static bool windowsSockInit();
    static void windowsSockCleanup();

    // Get IPv4 address mask
    static int ip4Mask(quint32 ip);

    static quint32 applyIp4Mask(quint32 ip, int nbits);
    static ip6_addr_t applyIp6Mask(ip6_addr_t ip, int nbits);

    static QByteArrayView ip6ToArrayView(const ip6_addr_t &ip);
    static const ip6_addr_t &arrayViewToIp6(const QByteArrayView &buf);

    // An IPv4-mapped IPv6 address is IPv4; an IPv6 scope id is dropped
    static ip_addr_t hostAddressToIp(const QHostAddress &address, bool &isIPv6);

    // IPv4 first
    static int compareIps(const ip_addr_t &a, bool aIsIPv6, const ip_addr_t &b, bool bIsIPv6);

    static bool isLoopbackIp(const ip_addr_t &ip, bool isIPv6);

    // False on a failed lookup; an address without a PTR record gets the empty name
    static bool getHostName(const QString &address, QString &hostName);

    static QStringList loopbackBroadcastNetworks();
    static QStringList localIpNetworks();
    static QString localIpNetworksText(int count = -1);

    static QString protocolName(quint8 ipProto);

    // The protocol's number by its name or number, e.g. "TCP" or "6"
    static quint8 protocolNumber(const QStringView name, bool &ok);

    // Else the ports may be e.g. an ICMP type and code
    static bool hasPorts(quint8 ipProto);

    static QString serviceName(quint16 port);
    static quint16 serviceToPort(const QStringView name, ProtocolType proto, bool &ok);
};

#endif // NETUTIL_H
