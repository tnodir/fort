#include "dnssystemqueriescheck.h"

#include <QHostInfo>
#include <QRandomGenerator>

#include <dns/dnsquery.h>

namespace {

// Never exists (RFC 2606): the upstream servers answer NXDOMAIN, if the query bypasses the listener
inline constexpr char checkNameSuffix[] = ".fort-nrpt-check.invalid";

// The Dnscache applies the rule a bit later and the network may be not connected yet, e.g. at the
// system's start
inline constexpr int retryCount = 3;
inline constexpr int retryInterval = 5 * 1000; // msecs

QString uniqueCheckName()
{
    // Not cached by the system resolver
    const quint64 id = QRandomGenerator::global()->generate64();

    return QString::number(id, 16) + checkNameSuffix;
}

}

DnsSystemQueriesCheck::DnsSystemQueriesCheck(QObject *parent) : QObject(parent)
{
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(retryInterval);

    connect(&m_retryTimer, &QTimer::timeout, this, &DnsSystemQueriesCheck::lookup);
}

void DnsSystemQueriesCheck::start(bool retry)
{
    abort();

    m_retriesLeft = retry ? retryCount : 0;

    m_startTimer.start();

    lookup();
}

void DnsSystemQueriesCheck::abort()
{
    m_retryTimer.stop();

    if (!isLookingUp())
        return;

    QHostInfo::abortHostLookup(m_lookupId);

    endLookup();
}

bool DnsSystemQueriesCheck::checkQuery(const DnsQuery &query)
{
    if (m_name.isEmpty() || query.name().compare(m_name, Qt::CaseInsensitive) != 0)
        return false;

    m_received = true;

    return true;
}

void DnsSystemQueriesCheck::lookup()
{
    m_received = false;
    m_name = uniqueCheckName();

    m_lookupId = QHostInfo::lookupHost(m_name, this, &DnsSystemQueriesCheck::onLookedUp);
}

void DnsSystemQueriesCheck::endLookup()
{
    m_lookupId = -1;
    m_name.clear();
}

void DnsSystemQueriesCheck::onLookedUp(const QHostInfo &info)
{
    // Of an aborted lookup
    if (info.lookupId() != m_lookupId)
        return;

    endLookup();

    if (!m_received && m_retriesLeft > 0) {
        --m_retriesLeft;
        m_retryTimer.start();
        return;
    }

    emit finished(m_received);
}
