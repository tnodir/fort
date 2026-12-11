#ifndef PROXYSERVER_H
#define PROXYSERVER_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>

#include "proxy_types.h"

struct ProxyServer
{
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
