#include "proxy.h"

#include <QStringList>

bool Proxy::isOptionsEqual(const Proxy &o) const
{
    return proxyLocals == o.proxyLocals && proxyUdp == o.proxyUdp && type == o.type
            && port == o.port && notes == o.notes && host == o.host && userName == o.userName
            && password == o.password;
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

QStringList Proxy::typeNames()
{
    return { "SOCKS5", "HTTP" };
}

bool Proxy::isCredentialTooLong(const QString &text)
{
    return text.toUtf8().size() > socks5FieldMaxSize;
}
