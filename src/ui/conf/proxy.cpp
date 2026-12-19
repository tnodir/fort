#include "proxy.h"

#include <QStringList>

#include <proxy/proxyserver.h>

bool Proxy::isOptionsEqual(const Proxy &o) const
{
    return proxyLocals == o.proxyLocals && filterLocalhost == o.filterLocalhost
            && proxyIPv6 == o.proxyIPv6 && proxyUdp == o.proxyUdp && proxyDns == o.proxyDns
            && isServerEqual(o) && isZonesEqual(o) && notes == o.notes;
}

bool Proxy::isServerEqual(const Proxy &o) const
{
    return type == o.type && port == o.port && host == o.host && userName == o.userName
            && password == o.password;
}

bool Proxy::isZonesEqual(const Proxy &o) const
{
    return zones.accept_mask == o.zones.accept_mask && zones.reject_mask == o.zones.reject_mask;
}

bool Proxy::isNameEqual(const Proxy &o) const
{
    return name == o.name;
}

QString Proxy::hostPort() const
{
    // An IPv6 address is enclosed in brackets
    const QString hostText = host.contains(':') ? '[' + host + ']' : host;

    return hostText + ':' + QString::number(port);
}

Proxy::Field Proxy::validate() const
{
    if (name.isEmpty())
        return FieldName;

    return validateServer();
}

Proxy::Field Proxy::validateServer() const
{
    if (host.isEmpty())
        return FieldHost;

    if (port == 0)
        return FieldPort;

    // HTTP sends them in Base64
    if (type != ProxyTypeSocks5)
        return FieldNone;

    if (isCredentialTooLong(userName))
        return FieldUserName;

    if (isCredentialTooLong(password))
        return FieldPassword;

    return FieldNone;
}

ProxyServer Proxy::toServer() const
{
    ProxyServer server;

    server.type = type;
    server.id = proxyId;
    server.port = port;
    server.host = host;
    server.userName = userName.toUtf8();
    server.password = password.toUtf8();

    QHostAddress address;
    if (address.setAddress(host)) {
        server.addresses = { address };
    }

    return server;
}

QStringList Proxy::typeNames()
{
    return { "SOCKS5", "HTTP" };
}

bool Proxy::isCredentialTooLong(const QString &text)
{
    return text.toUtf8().size() > socks5FieldMaxSize;
}
