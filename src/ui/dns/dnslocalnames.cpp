#include "dnslocalnames.h"

#include <util/net/hostrange.h>

namespace {

// The special-use (RFC 6761, 6762, 8375), the de facto routers' and the reserved private top-level
// (ICANN's internal) domains
inline constexpr const char *localDomains[] = {
    "local",
    "home.arpa",
    "lan",
    "home",
    "internal",
    "intranet",
    "private",
    "corp",
};

// The reverse lookups' domains of the private (RFC 1918), link-local and unique local addresses
inline constexpr const char *localReverseDomains[] = {
    "10.in-addr.arpa",
    "16.172.in-addr.arpa",
    "17.172.in-addr.arpa",
    "18.172.in-addr.arpa",
    "19.172.in-addr.arpa",
    "20.172.in-addr.arpa",
    "21.172.in-addr.arpa",
    "22.172.in-addr.arpa",
    "23.172.in-addr.arpa",
    "24.172.in-addr.arpa",
    "25.172.in-addr.arpa",
    "26.172.in-addr.arpa",
    "27.172.in-addr.arpa",
    "28.172.in-addr.arpa",
    "29.172.in-addr.arpa",
    "30.172.in-addr.arpa",
    "31.172.in-addr.arpa",
    "168.192.in-addr.arpa",
    "254.169.in-addr.arpa",
    "c.f.ip6.arpa",
    "d.f.ip6.arpa",
    "8.e.f.ip6.arpa",
    "9.e.f.ip6.arpa",
    "a.e.f.ip6.arpa",
    "b.e.f.ip6.arpa",
};

}

DnsLocalNames::DnsLocalNames()
{
    buildDomains();
}

void DnsLocalNames::setSearchDomains(const QStringList &searchDomains)
{
    if (m_searchDomains == searchDomains)
        return;

    m_searchDomains = searchDomains;

    buildDomains();
}

bool DnsLocalNames::isLocal(QStringView name) const
{
    const QByteArray key = HostRange::normalizedKey(name);
    if (key.isEmpty())
        return false;

    // A single-label name is of the adapters' search domains
    if (!key.contains('.'))
        return true;

    bool found = false;

    const auto matchKey = [&](QByteArrayView view) {
        found |= m_domains.contains(QByteArray::fromRawData(view.data(), view.size()));
    };

    HostRange::walkName(key, matchKey, matchKey);

    return found;
}

QByteArray DnsLocalNames::multicastName(QStringView name) const
{
    const QByteArray key = HostRange::normalizedKey(name);
    if (key.isEmpty())
        return {};

    const int dot = key.indexOf('.');
    if (dot < 0 || key.endsWith(".local"))
        return key;

    // The single label of a search domain's name
    return m_searchDomainKeys.contains(key.mid(dot + 1)) ? key.left(dot) : QByteArray();
}

void DnsLocalNames::buildDomains()
{
    m_domains.clear();
    m_searchDomainKeys.clear();

    for (const char *domain : localDomains) {
        m_domains.insert(domain);
    }

    for (const char *domain : localReverseDomains) {
        m_domains.insert(domain);
    }

    for (const QString &domain : std::as_const(m_searchDomains)) {
        const QByteArray key = HostRange::normalizedKey(domain);
        if (!key.isEmpty()) {
            m_domains.insert(key);
            m_searchDomainKeys.append(key);
        }
    }
}
