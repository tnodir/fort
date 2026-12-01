#ifndef DNSLOCALNAMES_H
#define DNSLOCALNAMES_H

#include <QByteArray>
#include <QSet>
#include <QStringList>

// The names of the local network, to be resolved by the adapters' DNS servers: the single-label
// names, the special-use and private domains, the reverse lookups of the private addresses, and the
// adapters' search domains
class DnsLocalNames
{
public:
    DnsLocalNames();

    // Rebuilds the domains, when the list is changed
    void setSearchDomains(const QStringList &searchDomains);

    bool isLocal(QStringView name) const;

    // The local name to resolve by LLMNR and mDNS, else empty: a single-label name, the single
    // label of a search domain's name, or a .local name
    QByteArray multicastName(QStringView name) const;

private:
    void buildDomains();

private:
    QStringList m_searchDomains;

    QList<QByteArray> m_searchDomainKeys; // normalized

    QSet<QByteArray> m_domains; // normalized keys
};

#endif // DNSLOCALNAMES_H
