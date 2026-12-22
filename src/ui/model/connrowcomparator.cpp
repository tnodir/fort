#include "connrowcomparator.h"

#include <QSet>

#include <appinfo/appinfocache.h>
#include <fortglobal.h>
#include <hostinfo/hostinfocache.h>
#include <util/compareutil.h>
#include <util/fileutil.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

#include "connlistmodel.h"

using namespace Fort;

namespace {

int compareTexts(const QString &a, const QString &b)
{
    return QString::compare(a, b, Qt::CaseInsensitive);
}

int compareIps(const ConnRow &a, const ConnRow &b, ip_addr_t Conn::*ip)
{
    return NetUtil::compareIps(a.*ip, a.isIPv6, b.*ip, b.isIPv6);
}

int compareAppNames(ConnRowComparator &c, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(c.appName(a), c.appName(b));
}

int compareFileNames(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(FileUtil::fileName(a.appPath), FileUtil::fileName(b.appPath));
}

int compareFilePaths(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(a.appPath, b.appPath);
}

int compareProcessIds(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.pid, b.pid);
}

int compareProtocolNames(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(NetUtil::protocolName(a.ipProto), NetUtil::protocolName(b.ipProto));
}

int compareLocalHostNames(ConnRowComparator &c, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(c.localHostName(a), c.localHostName(b));
}

int compareLocalIps(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return compareIps(a, b, &Conn::localIp);
}

int compareLocalPorts(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.localPort, b.localPort);
}

int compareRemoteHostNames(ConnRowComparator &c, const ConnRow &a, const ConnRow &b)
{
    return compareTexts(c.remoteHostName(a), c.remoteHostName(b));
}

int compareRemoteIps(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return compareIps(a, b, &Conn::remoteIp);
}

int compareRemotePorts(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.remotePort, b.remotePort);
}

int compareCountries(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.country, b.country);
}

int compareDirections(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.inbound, b.inbound);
}

int compareActions(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    // Allowed, Blocked, Dropped
    if (a.blocked != b.blocked) {
        return CompareUtil::compareValues(a.blocked, b.blocked);
    }

    return CompareUtil::compareValues(a.dropped, b.dropped);
}

int compareReasons(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.reason, b.reason);
}

int compareTimes(ConnRowComparator & /*c*/, const ConnRow &a, const ConnRow &b)
{
    return CompareUtil::compareValues(a.connId, b.connId);
}

using compareConnRows_func = int (*)(ConnRowComparator &c, const ConnRow &a, const ConnRow &b);

static const compareConnRows_func compareConnRows_funcList[] = {
    &compareAppNames,
    &compareFileNames,
    &compareFilePaths,
    &compareProcessIds,
    &compareProtocolNames,
    &compareLocalHostNames,
    &compareLocalIps,
    &compareLocalPorts,
    &compareRemoteHostNames,
    &compareRemoteIps,
    &compareRemotePorts,
    &compareCountries,
    &compareDirections,
    &compareActions,
    &compareReasons,
    &compareTimes,
};
static_assert(std::size(compareConnRows_funcList) == int(ConnListColumn::Count));

}

ConnRowComparator::HostKey::HostKey(const ip_addr_t &hostIp, bool isHostIPv6) : isIPv6(isHostIPv6)
{
    if (isHostIPv6) {
        ip.v6 = hostIp.v6;
    } else {
        ip.v4 = hostIp.v4;
    }
}

int ConnRowComparator::compare(const ConnRow &a, const ConnRow &b, ConnListColumn column)
{
    const compareConnRows_func func = compareConnRows_funcList[int(column)];

    return func(*this, a, b);
}

bool ConnRowComparator::refreshNames()
{
    const bool appsChanged = refreshAppNames();
    const bool hostsChanged = refreshHostNames();

    return appsChanged || hostsChanged;
}

void ConnRowComparator::trimHostNames(const QVector<ConnRow> &connRows)
{
    // A row has a local and a remote host
    if (m_hostNames.size() <= connRows.size() * 2)
        return;

    QSet<HostKey> keys;
    for (const auto &connRow : connRows) {
        keys.insert(HostKey(connRow.localIp, connRow.isIPv6));
        keys.insert(HostKey(connRow.remoteIp, connRow.isIPv6));
    }

    m_hostNames.removeIf(
            [&](const QHash<HostKey, QString>::iterator &it) { return !keys.contains(it.key()); });
}

void ConnRowComparator::clear()
{
    m_appNames.clear();
    m_hostNames.clear();
}

QString ConnRowComparator::appName(const ConnRow &connRow)
{
    const QString &appPath = connRow.appPath;

    const auto it = m_appNames.constFind(appPath);
    if (it != m_appNames.constEnd()) {
        return it.value();
    }

    return *m_appNames.insert(appPath, appInfoCache()->appName(appPath));
}

QString ConnRowComparator::localHostName(const ConnRow &connRow)
{
    return hostName(connRow.localIp, connRow.isIPv6);
}

QString ConnRowComparator::remoteHostName(const ConnRow &connRow)
{
    if (!connRow.remoteHost.isEmpty()) {
        return connRow.remoteHost;
    }

    return hostName(connRow.remoteIp, connRow.isIPv6);
}

// Takes only the cached PTR names: only the shown rows look up their addresses
QString ConnRowComparator::hostName(const ip_addr_t &ip, bool isIPv6)
{
    const HostKey key(ip, isIPv6);

    const auto it = m_hostNames.constFind(key);
    if (it != m_hostNames.constEnd()) {
        return it.value();
    }

    QString name = hostInfoCache()->cachedHostName(ip, isIPv6);
    if (name.isEmpty()) {
        name = NetFormatUtil::ipToAddressText(ip, isIPv6);
    }

    return *m_hostNames.insert(key, name);
}

bool ConnRowComparator::refreshAppNames()
{
    bool changed = false;

    for (auto it = m_appNames.begin(); it != m_appNames.end(); ++it) {
        const QString name = appInfoCache()->appName(it.key());

        if (it.value() != name) {
            it.value() = name;
            changed = true;
        }
    }

    return changed;
}

bool ConnRowComparator::refreshHostNames()
{
    bool changed = false;

    for (auto it = m_hostNames.begin(); it != m_hostNames.end(); ++it) {
        const HostKey &key = it.key();
        const QString name = hostInfoCache()->cachedHostName(key.ip, key.isIPv6 != 0);

        // A name evicted from the cache is kept: else its row would move and be looked up again
        if (!name.isEmpty() && it.value() != name) {
            it.value() = name;
            changed = true;
        }
    }

    return changed;
}
