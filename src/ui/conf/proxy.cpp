#include "proxy.h"

#include <QStringList>

bool Proxy::isOptionsEqual(const Proxy &o) const
{
    return proxyLocals == o.proxyLocals && remoteDns == o.remoteDns && type == o.type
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

QStringList Proxy::typeNames()
{
    return { "SOCKS5", "HTTP" };
}
