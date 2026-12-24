#ifndef NETFORMATUTIL_H
#define NETFORMATUTIL_H

#include <QObject>
#include <QString>

#include <common/common_types.h>

class NetFormatUtil
{
public:
    // Convert IPv4 address from text to number
    static quint32 textToIp4(const QStringView text, bool *ok = nullptr);
    static quint32 textToIp4(const char *text, bool *ok = nullptr);

    // Convert IPv4 address from number to text
    static QString ip4ToText(quint32 ip);

    // Convert IPv6 address from text to number
    static ip6_addr_t textToIp6(const QStringView text, bool *ok = nullptr);
    static ip6_addr_t textToIp6(const char *text, bool *ok = nullptr);

    // Convert IPv6 address from number to text
    static QString ip6ToText(const ip6_addr_t ip);

    static QString ipToText(const ip_addr_t ip, bool isIPv6 = false);

    // Convert IPv4 or IPv6 address from text to number: "1.1.1.1", "::1" or "[::1]"
    static bool textToIp(const QString &text, ip_addr_t &ip, bool &isIPv6);

    // e.g. "1.1.1.1", "[::1]": the IPv6 address is in brackets, as in the rules' text
    static QString ipToAddressText(const ip_addr_t ip, bool isIPv6 = false);

    // The host's name as is, or its address, e.g. "example.com", "1.1.1.1", "[::1]"
    static QString hostToAddressText(const QString &host);

    // e.g. "1.1.1.1:53", "[::1]:53"
    static QString ipPortToAddressText(const ip_addr_t ip, quint16 port, bool isIPv6 = false);
};

#endif // NETFORMATUTIL_H
