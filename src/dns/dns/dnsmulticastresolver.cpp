#include "dnsmulticastresolver.h"

#include <QLoggingCategory>
#include <QMutex>
#include <QtEndian>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <windns.h>

#include <ares.h>

struct DnsMulticastOwner
{
    DnsMulticastResolver *resolver = nullptr; // null after the resolver's deletion
    QMutex mutex;
};

#if !defined(FORT_WIN7_COMPAT)

struct DnsMulticastQuery
{
    std::shared_ptr<DnsMulticastOwner> owner;
    DnsRequest request;
    DnsAnswer failedAnswer;
    QString name;
    DNS_QUERY_REQUEST queryRequest = {};
    DNS_QUERY_RESULT result = { .Version = DNS_QUERY_RESULTS_VERSION1 };
};

namespace {

const QLoggingCategory LC("dns.multicastResolver");

// The addresses of the query's type
DnsAddresses readAddresses(const DNS_RECORD *records, quint16 type)
{
    DnsAddresses addresses;

    for (const DNS_RECORD *rec = records; rec != nullptr; rec = rec->pNext) {
        if (rec->wType != type)
            continue;

        if (type == DNS_TYPE_A) {
            addresses.addIp4(qFromBigEndian<quint32>(&rec->Data.A.IpAddress));
        } else {
            addresses.addIp6(reinterpret_cast<const quint8 *>(rec->Data.AAAA.Ip6Address.IP6Byte));
        }

        addresses.addTtl(rec->dwTtl);
    }

    return addresses;
}

bool isNameFound(const DNS_QUERY_RESULT &result)
{
    return result.QueryStatus == ERROR_SUCCESS || result.QueryStatus == DNS_INFO_NO_RECORDS;
}

DnsAnswer addressesAnswer(const DnsRequest &request, const DnsAddresses &addresses)
{
    DnsAnswer answer;
    answer.setAddresses(request.query, addresses, request.responseSizeMax());

    return answer;
}

// The result is of the query or of the system's callback
void completeQuery(DnsMulticastQuery *query, const DNS_QUERY_RESULT &result)
{
    const std::unique_ptr<DnsMulticastQuery> queryPtr(query);

    const DnsRequest &request = query->request;

    qCDebug(LC) << "Resolved:" << query->name << request.query.type()
                << "status:" << result.QueryStatus;

    const bool found = isNameFound(result);
    const DnsAddresses addresses = readAddresses(result.pQueryRecords, request.query.type());

    if (result.pQueryRecords) {
        DnsRecordListFree(result.pQueryRecords, DnsFreeRecordList);
    }

    const QMutexLocker locker(&query->owner->mutex);

    DnsMulticastResolver *resolver = query->owner->resolver;
    if (!resolver)
        return;

    // The answer is built in the resolver's thread
    QMetaObject::invokeMethod(
            resolver,
            [=, failedAnswer = query->failedAnswer] {
                emit resolver->resolved(
                        request, found ? addressesAnswer(request, addresses) : failedAnswer);
            },
            Qt::QueuedConnection);
}

VOID WINAPI onQueryCompleted(PVOID context, PDNS_QUERY_RESULT result)
{
    completeQuery(static_cast<DnsMulticastQuery *>(context), *result);
}

}

#endif

DnsMulticastResolver::DnsMulticastResolver(QObject *parent) :
    QObject(parent), m_owner(std::make_shared<DnsMulticastOwner>())
{
    m_owner->resolver = this;
}

DnsMulticastResolver::~DnsMulticastResolver()
{
    const QMutexLocker locker(&m_owner->mutex);

    m_owner->resolver = nullptr;
}

bool DnsMulticastResolver::resolve(
        const DnsRequest &request, const QString &name, const DnsAnswer &failedAnswer)
{
#if defined(FORT_WIN7_COMPAT)
    // Windows 7 doesn't apply the NRPT rule to the local names: it falls back to them itself
    Q_UNUSED(request);
    Q_UNUSED(name);
    Q_UNUSED(failedAnswer);
    return false;
#else
    const quint16 type = request.query.type();
    if (type != ARES_REC_TYPE_A && type != ARES_REC_TYPE_AAAA)
        return false;

    auto query = new DnsMulticastQuery {
        .owner = m_owner,
        .request = request,
        .failedAnswer = failedAnswer,
        .name = name,
    };

    query->queryRequest = {
        .Version = DNS_QUERY_REQUEST_VERSION1,
        .QueryName = reinterpret_cast<PCWSTR>(query->name.utf16()),
        .QueryType = type,
        // LLMNR and mDNS: no flag adds NetBIOS
        .QueryOptions = DNS_QUERY_MULTICAST_ONLY,
        .pQueryCompletionCallback = onQueryCompleted,
        .pQueryContext = query,
    };

    const DNS_STATUS status = DnsQueryEx(&query->queryRequest, &query->result, nullptr);

    // Completed at once: not called back, the result's status isn't set on an error
    if (status != DNS_REQUEST_PENDING) {
        query->result.QueryStatus = status;
        completeQuery(query, query->result);
    }

    return true;
#endif
}
