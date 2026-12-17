#include "dnsplainresolver.h"

#include <QLoggingCategory>

#include <memory>

#include <ares.h>

#include "aresprivate.h"
#include "dnsutil.h"

struct DnsResolveContext
{
    quint16 qid = 0; // set by c-ares for the sent query only
    DnsPlainResolver *resolver = nullptr;
    DnsRequest request;
};

namespace {

const QLoggingCategory LC("dns.plainResolver");

// Each try sends the query to every server with a timeout up to queryMaxTimeoutMs: fail the query
// unanswered by a server in up to 2 s instead of c-ares's 3 tries of 2, 4 and 8 s
inline constexpr int queryTries = 2;

// Also limits the first query's timeout, 2 s by default, while the server has no metrics
inline constexpr int queryMaxTimeoutMs = 1000;

}

DnsPlainResolver::DnsPlainResolver(QObject *parent) : DnsResolver(parent)
{
    ares_library_init(ARES_LIB_INIT_ALL);
}

DnsPlainResolver::~DnsPlainResolver()
{
    close();

    ares_library_cleanup();
}

bool DnsPlainResolver::open(const QStringList &servers)
{
    close();

    m_systemServers = servers.isEmpty();

    if (initChannel() && setServers(servers)) {
        removeLoopbackServers();
        return true;
    }

    close();
    return false;
}

void DnsPlainResolver::close()
{
    if (!m_channel)
        return;

    // Calls back the pending queries with ARES_EDESTRUCTION
    ares_destroy(m_channel);
    m_channel = nullptr;

    m_hasServers = true;
    m_serversGeneration = 0;

    m_pendingQueries.clear();
}

bool DnsPlainResolver::isOwnQuery(const DnsQuery &query) const
{
    const DnsResolveContext *context = m_pendingQueries.value(query.id());

    return context && DnsUtil::isSameQuestion(context->request.query.record(), query.record());
}

QStringList DnsPlainResolver::searchDomains() const
{
    QStringList domains;

    ares_channel_domains(
            m_channel,
            [](const char *domain, void *arg) {
                static_cast<QStringList *>(arg)->append(QString::fromLatin1(domain));
            },
            &domains);

    return domains;
}

void DnsPlainResolver::resolve(const DnsRequest &request)
{
    // The system's servers are re-read on the network's changes
    removeLoopbackServers();

    auto context = new DnsResolveContext { .resolver = this, .request = request };

    // Calls back on errors too
    const ares_status_t status = ares_send_dnsrec(
            m_channel, request.query.record(),
            [](void *arg, ares_status_t status, size_t /*timeouts*/,
                    const ares_dns_record_t *record) { onResolved(arg, status, record); },
            context, &context->qid);

    // The sent query is called back on the c-ares thread, after the return
    if (status == ARES_SUCCESS) {
        m_pendingQueries.insert(context->qid, context);
    }
}

bool DnsPlainResolver::initChannel()
{
    ares_options options = {};
    options.evsys = ARES_EVSYS_DEFAULT;
    // Without the cache: the clients cache themselves, and a cached answer has no query id
    options.qcache_max_ttl = 0;
    options.tries = queryTries;
    options.maxtimeout = queryMaxTimeoutMs;

    const int status = ares_init_options(&m_channel, &options,
            ARES_OPT_EVENT_THREAD | ARES_OPT_QUERY_CACHE | ARES_OPT_TRIES | ARES_OPT_MAXTIMEOUTMS);
    if (status != ARES_SUCCESS) {
        qCWarning(LC) << "Channel init error:" << ares_strerror(status);
        m_channel = nullptr;
        return false;
    }

    return true;
}

bool DnsPlainResolver::setServers(const QStringList &servers)
{
    if (servers.isEmpty())
        return true;

    const int status = ares_set_servers_csv(m_channel, servers.join(',').toLatin1().constData());
    if (status != ARES_SUCCESS) {
        qCWarning(LC) << "Servers error:" << servers << ares_strerror(status);
        return false;
    }

    return true;
}

void DnsPlainResolver::removeLoopbackServers()
{
    if (!m_systemServers)
        return;

    const bool hasServers =
            ares_channel_remove_loopback_servers(m_channel, &m_serversGeneration) != 0;
    if (m_hasServers == hasServers)
        return;

    m_hasServers = hasServers;

    if (!hasServers) {
        qCWarning(LC) << "No adapters' DNS servers but the loopback ones";
    }

    emit hasServersChanged();
}

void DnsPlainResolver::removePendingQuery(const DnsResolveContext *context)
{
    // The query failed at once isn't pending
    if (m_pendingQueries.value(context->qid) == context) {
        m_pendingQueries.remove(context->qid);
    }
}

void DnsPlainResolver::onResolved(void *arg, int status, const ares_dns_record *record)
{
    const std::shared_ptr<DnsResolveContext> context(static_cast<DnsResolveContext *>(arg));

    if (status == ARES_EDESTRUCTION)
        return;

    const DnsRequest &request = context->request;

    DnsAnswer answer;
    if (record) {
        answer.setRecord(request.query, record, request.responseSizeMax());
    } else {
        answer.setError(request.query, ares_strerror(status), ARES_RCODE_SERVFAIL);
    }

    DnsPlainResolver *resolver = context->resolver;

    // To the resolver's thread
    QMetaObject::invokeMethod(
            resolver,
            [=] {
                resolver->removePendingQuery(context.get());

                emit resolver->resolved(context->request, answer);
            },
            Qt::QueuedConnection);
}
