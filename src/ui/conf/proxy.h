#ifndef PROXY_H
#define PROXY_H

#include <QDateTime>
#include <QObject>

#include <proxy/proxy_types.h>

class Proxy
{
public:
    bool isOptionsEqual(const Proxy &o) const;
    bool isNameEqual(const Proxy &o) const;

    QString hostPort() const;

    static QStringList typeNames();

public:
    bool proxyLocals : 1 = false; // proxy the local addresses too
    bool remoteDns : 1 = false;

    ProxyType type = ProxyTypeSocks5;

    quint8 proxyId = 0;

    quint16 port = 0;

    QString name;
    QString notes;
    QString host;
    QString userName;
    QString password;

    QDateTime modTime;
};

#endif // PROXY_H
