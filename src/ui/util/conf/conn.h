#ifndef CONN_H
#define CONN_H

#include <QDateTime>
#include <QString>

#include <common/common_types.h>

// A collected connection
class Conn
{
public:
    // The proxied or relay's connection is logged by its original remote
    bool proxyOrigin() const { return proxied || proxyRelay; }

    // The inbound connection's remote port is ephemeral
    quint16 targetPort() const { return inbound ? localPort : remotePort; }

    bool isIPv6 : 1 = false;
    bool blocked : 1 = false;
    bool dropped : 1 = false;
    bool alerted : 1 = false;
    bool terminated : 1 = false; // by the Terminating Rule
    bool inherited : 1 = false;
    bool injected : 1 = false; // the System's packets injected by the process
    bool proxied : 1 = false; // to the proxy's relay: by its original remote
    bool proxyRelay : 1 = false; // the relay's to the proxy: by its original remote
    bool appAsked : 1 = false; // the pending one's: by the program's data, else by a Rule
    bool inbound : 1 = false;
    bool loopback : 1 = false;
    bool localNet : 1 = false; // the remote address is of the LAN addresses

    quint8 reason = 0;

    quint8 ipProto = 0;
    quint8 zoneId = 0;
    quint8 proxyId = 0; // of the proxied or relay's one's origin; else of the outbound one's App
    quint16 ruleId = 0;
    quint16 localPort = 0;
    quint16 remotePort = 0;
    quint16 country = 0; // 0 - no countries' table

    quint32 pid = 0;

    ip_addr_t localIp;
    ip_addr_t remoteIp;

    QString remoteHost; // by the DNS Client's answer to the process

    QString appPath;
    QString inheritAppPath;

    QDateTime connTime;
};

#endif // CONN_H
