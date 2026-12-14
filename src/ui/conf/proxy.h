#ifndef PROXY_H
#define PROXY_H

#include <QDateTime>
#include <QObject>

#include <proxy/proxy_types.h>

struct ProxyServer;

class Proxy
{
public:
    enum Field : qint8 {
        FieldNone = -1,
        FieldName = 0,
        FieldHost,
        FieldPort,
        FieldUserName,
        FieldPassword,
    };

    bool isOptionsEqual(const Proxy &o) const;
    bool isNameEqual(const Proxy &o) const;

    QString hostPort() const;

    // Returns the first invalid field
    Field validate() const;
    // Of the server's fields only
    Field validateServer() const;

    // The host's address when it's an IP address
    ProxyServer toServer() const;

    static QStringList typeNames();

private:
    static bool isCredentialTooLong(const QString &text);

public:
    bool proxyLocals : 1 = false; // proxy the local addresses too
    bool proxyUdp : 1 = true; // proxy UDP too (SOCKS5 only)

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
