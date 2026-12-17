#include "dnsclientmanager.h"

#include <QLoggingCategory>

namespace {

const QLoggingCategory LC("dns.clientManager");

// The programs keep the resolved addresses in their own caches and connections' pools
inline constexpr qint64 hostLifetimeMsecs = 60 * 60 * 1000;
inline constexpr qint64 purgePeriodMsecs = 60 * 1000;

// The lost listener's reopens: not in a loop of the session lost at once, the failed one retried
inline constexpr int listenerReopenMsecs = 10 * 1000;

}

DnsClientManager::DnsClientManager(const QString &hostsFilePath, QObject *parent) :
    QObject(parent), m_hostsFilePath(hostsFilePath), m_hosts(purgePeriodMsecs)
{
}

void DnsClientManager::setUp()
{
    if (hasHostsFile()) {
        DnsHostsFile::read(m_hostsFilePath, m_hosts);
    }

    connect(&m_listener, &DnsEtwListener::answerReceived, this, &DnsClientManager::addAnswer,
            Qt::QueuedConnection);
    connect(&m_listener, &DnsEtwListener::sessionLostChanged, this,
            &DnsClientManager::checkListener, Qt::QueuedConnection);

    m_reopenTimer.setSingleShot(true);
    connect(&m_reopenTimer, &QTimer::timeout, this, &DnsClientManager::reopenListener);

    // Windows 7 has no answers' events
    openListener();
}

void DnsClientManager::tearDown()
{
    m_reopenTimer.stop();

    m_listener.close();

    if (hasHostsFile()) {
        saveHosts();
    }
}

bool DnsClientManager::openListener()
{
    m_listenerReopenDeadline.setRemainingTime(listenerReopenMsecs);

    return m_listener.open();
}

void DnsClientManager::reopenListener()
{
    m_listener.close();

    if (!openListener()) {
        m_reopenTimer.start(listenerReopenMsecs);
    }
}

// The session stopped by another process
void DnsClientManager::checkListener()
{
    if (!m_listener.isOpened() || !m_listener.isSessionLost())
        return;

    m_reopenTimer.start(int(m_listenerReopenDeadline.remainingTime()));
}

void DnsClientManager::saveHosts()
{
    if (!DnsHostsFile::write(m_hostsFilePath, m_hosts)) {
        qCWarning(LC) << "Hosts file write error:" << m_hostsFilePath;
    }
}

DnsClientManager::ConnHostName DnsClientManager::connHostName(const ProcessIpKey &key) const
{
    const QString name = m_hosts.value(key);
    if (!name.isEmpty()) {
        return { .ofProcess = true, .name = name };
    }

    return { .name = m_hosts.value(ProcessIpKey(/*pid=*/0, key.ip, key.isIPv6)) };
}

void DnsClientManager::addForwarderAnswer(
        const QString &name, const DnsAddresses &addresses, qint64 lifetimeMsecs)
{
    addHosts(/*pid=*/0, addresses, name, QDeadlineTimer(lifetimeMsecs));
}

void DnsClientManager::addFlowHost(const ProcessIpKey &key, const QString &name)
{
    m_hosts.insert(key, name, QDeadlineTimer(hostLifetimeMsecs));
}

void DnsClientManager::addAnswer(const DnsClientAnswer &answer)
{
    addHosts(answer.processId(), answer.addresses(), answer.name(),
            QDeadlineTimer(hostLifetimeMsecs));
}

void DnsClientManager::addHosts(quint32 pid, const DnsAddresses &addresses, const QString &name,
        const QDeadlineTimer &deadline)
{
    for (const quint32 ip4 : addresses.ip4Array()) {
        ip_addr_t ip;
        ip.v4 = ip4;

        addHost(ProcessIpKey(pid, ip, /*isIPv6=*/false), name, deadline);
    }

    for (const ip6_addr_t &ip6 : addresses.ip6Array()) {
        ip_addr_t ip;
        ip.v6 = ip6;

        addHost(ProcessIpKey(pid, ip, /*isIPv6=*/true), name, deadline);
    }
}

void DnsClientManager::addHost(
        const ProcessIpKey &key, const QString &name, const QDeadlineTimer &deadline)
{
    // The forwarder's names don't change the logged ones
    if (key.pid == 0) {
        m_hosts.insert(key, name, deadline);
        return;
    }

    const QString oldName = m_hosts.value(key);

    m_hosts.insert(key, name, deadline);

    if (oldName != name) {
        emit hostNameAdded(key, name);
    }
}
