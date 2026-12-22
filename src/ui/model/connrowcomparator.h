#ifndef CONNROWCOMPARATOR_H
#define CONNROWCOMPARATOR_H

#include <QHash>
#include <QString>
#include <QVector>

#include <common/common_types.h>

#include <util/byteskey.h>

#include "connlistcolumn.h"

struct ConnRow;

// Compares the connections by a column's values; the programs' and hosts' names are cached: getting
// them checks the program's file, and they must not change during a sorting
class ConnRowComparator
{
public:
    /* The rows' order by the column's values: negative, 0 or positive */
    int compare(const ConnRow &a, const ConnRow &b, ConnListColumn column);

    /* Returns whether any of the cached names is changed */
    bool refreshNames();

    /* Removes the names of the hosts without rows, when there are many of them */
    void trimHostNames(const QVector<ConnRow> &connRows);

    void clear();

    QString appName(const ConnRow &connRow);
    QString localHostName(const ConnRow &connRow);
    QString remoteHostName(const ConnRow &connRow);

private:
    struct HostKey : BytesKey<HostKey>
    {
        HostKey(const ip_addr_t &hostIp, bool isHostIPv6);

        quint64 isIPv6 = 0; // not bool: no padding
        ip_addr_t ip { .data = {} };
    };

    static_assert(sizeof(HostKey) == 8 + sizeof(ip_addr_t), "HostKey has padding");

    /* The host's name, else its address */
    QString hostName(const ip_addr_t &ip, bool isIPv6);

    bool refreshAppNames();
    bool refreshHostNames();

private:
    QHash<QString, QString> m_appNames; // by app path
    QHash<HostKey, QString> m_hostNames;
};

#endif // CONNROWCOMPARATOR_H
