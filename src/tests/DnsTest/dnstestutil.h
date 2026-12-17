#pragma once

#include <ares.h>

#include <dns/dnsquery.h>
#include <dns/dnsutil.h>

namespace {

DnsRecordPtr createRecord(
        quint16 id, quint16 flags, const char *name, ares_dns_rec_type_t type = ARES_REC_TYPE_A)
{
    ares_dns_record_t *record = nullptr;
    ares_dns_record_create(&record, id, flags, ARES_OPCODE_QUERY, ARES_RCODE_NOERROR);
    ares_dns_record_query_add(record, name, type, ARES_CLASS_IN);

    return DnsRecordPtr(record, &ares_dns_record_destroy);
}

ares_dns_rr_t *addOpt(ares_dns_record_t *record, quint16 udpSize)
{
    ares_dns_rr_t *rr = nullptr;
    ares_dns_record_rr_add(
            &rr, record, ARES_SECTION_ADDITIONAL, "", ARES_REC_TYPE_OPT, ARES_CLASS_IN, 0);
    ares_dns_rr_set_u16(rr, ARES_RR_OPT_UDP_SIZE, udpSize);
    ares_dns_rr_set_u8(rr, ARES_RR_OPT_VERSION, 0);
    ares_dns_rr_set_u16(rr, ARES_RR_OPT_FLAGS, 0);

    return rr;
}

QByteArray writeQuery(quint16 id, const char *name, bool withOpt)
{
    const DnsRecordPtr record = createRecord(id, ARES_FLAG_RD, name);

    if (withOpt) {
        addOpt(record.get(), 4096);
    }

    return DnsUtil::writeRecord(record.get());
}

void addAddressRr(ares_dns_record_t *record, const char *name, const char *ip, quint32 ttl)
{
    const bool isIp6 = strchr(ip, ':') != nullptr;
    ares_dns_rr_t *rr = nullptr;

    ares_dns_record_rr_add(&rr, record, ARES_SECTION_ANSWER, name,
            isIp6 ? ARES_REC_TYPE_AAAA : ARES_REC_TYPE_A, ARES_CLASS_IN, ttl);

    if (isIp6) {
        ares_in6_addr addr;
        ares_inet_pton(AF_INET6, ip, &addr);
        ares_dns_rr_set_addr6(rr, ARES_RR_AAAA_ADDR, &addr);
    } else {
        in_addr addr;
        ares_inet_pton(AF_INET, ip, &addr);
        ares_dns_rr_set_addr(rr, ARES_RR_A_ADDR, &addr);
    }
}

// The answer to the query with the address 1.2.3.4
QByteArray writeAddressAnswer(const QByteArray &queryData)
{
    DnsQuery query;
    if (!query.parse(queryData))
        return {};

    const QByteArray name = query.name().toLatin1();

    const DnsRecordPtr record =
            createRecord(query.id(), ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA, name.constData());
    addAddressRr(record.get(), name.constData(), "1.2.3.4", 60);

    return DnsUtil::writeRecord(record.get());
}
}
