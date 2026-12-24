#include "netformatutil.h"

#define WIN32_LEAN_AND_MEAN
#include <ws2tcpip.h>

struct sock_addr
{
    union {
        struct sockaddr addr;
        struct sockaddr_in in;
    } u;
    int addrlen;
};

#define MAX_IPV4_LEN 16
#define MAX_IPV6_LEN 40

#define SOCK_ADDR_LEN offsetof(struct sock_addr, addrlen)

#define sock_addr_get_inp(sap) ((void *) &(sap)->u.in.sin_addr)

namespace {

QString trimIpText(const QString &text)
{
    const QString ipText = text.trimmed();

    // IPv6 address in brackets
    if (ipText.startsWith('[') && ipText.endsWith(']')) {
        return ipText.mid(1, ipText.size() - 2);
    }

    return ipText;
}

}

quint32 NetFormatUtil::textToIp4(const QStringView text, bool *ok)
{
    quint32 ip4;

    const bool res = InetPtonW(AF_INET, (PCWSTR) text.utf16(), &ip4) == 1;

    if (ok) {
        *ok = res;
    } else if (!res) {
        ip4 = 0;
    }

    return ntohl(*((unsigned long *) &ip4));
}

quint32 NetFormatUtil::textToIp4(const char *text, bool *ok)
{
    return textToIp4(QString::fromLatin1(text), ok);
}

QString NetFormatUtil::ip4ToText(quint32 ip)
{
    quint32 ip4 = htonl((unsigned long) ip);
    wchar_t buf[MAX_IPV4_LEN];

    if (!InetNtopW(AF_INET, (PVOID) &ip4, buf, MAX_IPV4_LEN))
        return QString();

    return QString::fromWCharArray(buf);
}

ip6_addr_t NetFormatUtil::textToIp6(const QStringView text, bool *ok)
{
    ip6_addr_t ip6;

    const bool res = InetPtonW(AF_INET6, (PCWSTR) text.utf16(), &ip6) == 1;

    if (ok) {
        *ok = res;
    } else if (!res) {
        memset(&ip6, 0, sizeof(ip6));
    }

    return ip6;
}

ip6_addr_t NetFormatUtil::textToIp6(const char *text, bool *ok)
{
    return textToIp6(QString::fromLatin1(text), ok);
}

QString NetFormatUtil::ip6ToText(const ip6_addr_t ip)
{
    wchar_t buf[MAX_IPV6_LEN];

    if (!InetNtopW(AF_INET6, (PVOID) &ip, buf, MAX_IPV6_LEN))
        return QString();

    return QString::fromWCharArray(buf);
}

QString NetFormatUtil::ipToText(const ip_addr_t ip, bool isIPv6)
{
    return isIPv6 ? ip6ToText(ip.v6) : ip4ToText(ip.v4);
}

bool NetFormatUtil::textToIp(const QString &text, ip_addr_t &ip, bool &isIPv6)
{
    const QString ipText = trimIpText(text);

    isIPv6 = ipText.contains(':');

    bool ok = false;

    if (isIPv6) {
        ip.v6 = textToIp6(ipText, &ok);
    } else {
        ip.v4 = textToIp4(ipText, &ok);
    }

    return ok;
}

QString NetFormatUtil::ipToAddressText(const ip_addr_t ip, bool isIPv6)
{
    const QString text = ipToText(ip, isIPv6);

    if (isIPv6) {
        return '[' + text + ']';
    }

    return text;
}

QString NetFormatUtil::hostToAddressText(const QString &host)
{
    ip_addr_t ip;
    bool isIPv6 = false;

    return textToIp(host, ip, isIPv6) ? ipToAddressText(ip, isIPv6) : host;
}

QString NetFormatUtil::ipPortToAddressText(const ip_addr_t ip, quint16 port, bool isIPv6)
{
    return ipToAddressText(ip, isIPv6) + ':' + QString::number(port);
}
