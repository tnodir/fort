#ifndef NETADAPTER_H
#define NETADAPTER_H

#include <QString>
#include <QVector>

#include <common/common_types.h>

struct NetAdapter
{
    bool isNull() const { return guid.isEmpty(); }

    // The current address while the adapter still has it, else its first one; zero: none
    quint32 selectIp4(quint32 currentIp) const;
    ip6_addr_t selectIp6(const ip6_addr_t &currentIp) const;

    static NetAdapter byGuid(const QVector<NetAdapter> &adapters, const QString &guid);

    // The system's network interfaces but the loopback one: without addresses too
    static QVector<NetAdapter> systemAdapters();

    QString guid; // e.g. "{4D36E972-E325-11CE-BFC1-08002BE10318}"
    QString name; // of the connection, e.g. "Ethernet"

    // The routable addresses ready for use, by preference
    QVector<quint32> ip4List;
    QVector<ip6_addr_t> ip6List;
};

#endif // NETADAPTER_H
