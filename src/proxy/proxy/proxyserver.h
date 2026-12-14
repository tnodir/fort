#ifndef PROXYSERVER_H
#define PROXYSERVER_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>

#include <common/fortconf.h>

#include "proxy_types.h"

struct ProxyServer
{
    // Of the proxies' masks
    static constexpr quint32 idBit(quint8 id) { return quint32(1) << (id - 1); }

    // Of the Proxy with the id: -1 when none
    static int indexById(const QList<ProxyServer> &proxies, quint8 id)
    {
        const int count = int(proxies.size());
        for (int i = 0; i < count; ++i) {
            if (proxies[i].id == id)
                return i;
        }
        return -1;
    }

    static constexpr bool isIdValid(quint8 id) { return id != 0 && id <= FORT_CONF_PROXY_MAX; }

    // Ignores the addresses: they are refreshed by the owner for the same host
    bool isSameServer(const ProxyServer &other) const
    {
        return type == other.type && port == other.port && host == other.host
                && userName == other.userName && password == other.password;
    }

    ProxyType type = ProxyTypeSocks5;

    quint8 id = 0; // 1...FORT_CONF_PROXY_MAX

    quint16 port = 0;

    QString host;

    // The proxy host's addresses, resolved by the owner
    QList<QHostAddress> addresses;

    QByteArray userName;
    QByteArray password;
};

// The original destination of the redirected connection
struct ProxyTarget
{
    quint16 port = 0;

    QHostAddress address;

    // Sent instead of the address when known
    QByteArray hostName;
};

#endif // PROXYSERVER_H
