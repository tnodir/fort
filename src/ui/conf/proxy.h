#ifndef PROXY_H
#define PROXY_H

#include <QDateTime>
#include <QObject>

#include <common/common_types.h>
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
    bool isServerEqual(const Proxy &o) const;
    bool isZonesEqual(const Proxy &o) const;
    bool isNameEqual(const Proxy &o) const;

    QString hostPort() const;

    // Returns the first invalid field
    Field validate() const;
    // Of the server's fields only
    Field validateServer() const;

    // The host's address when it's an IP address
    ProxyServer toServer() const;

    static QStringList typeNames();

    // No Proxy relay on Windows 7
    static constexpr bool isSupported()
    {
#if defined(FORT_WIN7_COMPAT)
        return false;
#else
        return true;
#endif
    }

private:
    static bool isCredentialTooLong(const QString &text);

public:
    bool proxyLocals : 1 = false; // proxy the local addresses too
    bool filterLocalhost : 1 = false; // filter the Programs' outbound Localhost by their rules
    bool proxyIPv6 : 1 = true; // proxy IPv6 too, else the Programs fall back to IPv4
    bool proxyUdp : 1 = true; // proxy UDP too (SOCKS5 only)
    bool proxyDns : 1 = false; // send the Programs' DNS queries through the proxy

    ProxyType type = ProxyTypeSocks5;

    quint8 proxyId = 0;

    quint16 port = 0;

    FORT_CONF_RULE_ZONES zones = {}; // proxy only to the accepted Zones, not to the rejected ones

    QString name;
    QString notes;
    QString host;
    QString userName;
    QString password;

    QDateTime modTime;
};

#endif // PROXY_H
