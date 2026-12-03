#include "hostinfocache.h"

#include <util/conf/conn.h>
#include <util/net/netformatutil.h>

#include "hostinfomanager.h"

namespace {

// The PTR names change too (by the hosts file, the DNS records): an address shown longer is looked
// up again, keeping its old name till the answer
inline constexpr qint64 lookupIntervalMsecs = 10 * 60 * 1000;

}

HostInfoCache::HostInfoCache(QObject *parent) :
    QObject(parent), m_manager(new HostInfoManager(this)), m_cache(1000)
{
    connect(m_manager, &HostInfoManager::lookupFinished, this,
            &HostInfoCache::handleFinishedLookup);

    connect(&m_triggerTimer, &QTimer::timeout, this, &HostInfoCache::cacheChanged);
}

HostInfoCache::~HostInfoCache()
{
    clear();
    close();
}

QString HostInfoCache::hostName(const ip_addr_t &ip, bool isIPv6)
{
    return hostName(NetFormatUtil::ipToText(ip, isIPv6));
}

// Doesn't look up the address: neither inserts into the cache, nor evicts from it
QString HostInfoCache::cachedHostName(const ip_addr_t &ip, bool isIPv6) const
{
    const HostInfo *hostInfo = m_cache.object(NetFormatUtil::ipToText(ip, isIPv6));

    return hostInfo ? hostInfo->hostName : QString();
}

// The host name the program asked, else the remote address's PTR name
QString HostInfoCache::remoteHostName(const Conn &conn, bool cachedOnly)
{
    if (!conn.remoteHost.isEmpty()) {
        return conn.remoteHost;
    }

    return cachedOnly ? cachedHostName(conn.remoteIp, conn.isIPv6)
                      : hostName(conn.remoteIp, conn.isIPv6);
}

QString HostInfoCache::hostName(const QString &address)
{
    HostInfo *hostInfo = m_cache.object(address);

    if (!hostInfo) {
        hostInfo = new HostInfo();

        if (!m_cache.insert(address, hostInfo, 1))
            return {}; /* hostInfo is deleted */
    }

    if (hostInfo->lookupDeadline.hasExpired()) {
        hostInfo->lookupDeadline.setRemainingTime(lookupIntervalMsecs);

        m_manager->lookupHost(address);
    }

    return hostInfo->hostName;
}

void HostInfoCache::clear()
{
    m_manager->clear();
    m_cache.clear();

    emitCacheChanged();
}

void HostInfoCache::close()
{
    m_manager->abortWorkers();
}

void HostInfoCache::handleFinishedLookup(const QString &address, const QString &hostName)
{
    HostInfo *hostInfo = m_cache.object(address);
    if (!hostInfo)
        return;

    if (hostInfo->hostName == hostName)
        return;

    hostInfo->hostName = hostName;

    emitCacheChanged();
}

void HostInfoCache::emitCacheChanged()
{
    m_triggerTimer.startTrigger();
}
