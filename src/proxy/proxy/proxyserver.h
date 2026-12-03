#ifndef PROXYSERVER_H
#define PROXYSERVER_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>

#include "proxy_types.h"

struct ProxyServer
{
    bool isValid() const { return id != 0 && port != 0 && !addresses.isEmpty(); }

    bool hasAuth() const { return !userName.isEmpty(); }

    ProxyType type = ProxyTypeSocks5;

    quint8 id = 0; // 1...FORT_CONF_PROXY_MAX

    quint16 port = 0;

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

    // Sent instead of the address when known (Remote DNS)
    QByteArray hostName;
};

#endif // PROXYSERVER_H
