#include "dnsquery.h"

#include <ares.h>

#include "dnsutil.h"

namespace {

inline constexpr quint16 udpSizeMin = 512; // without EDNS

quint8 checkErrorRcode(const ares_dns_record_t *record)
{
    if (ares_dns_record_get_opcode(record) != ARES_OPCODE_QUERY)
        return ARES_RCODE_NOTIMP;

    return ARES_RCODE_NOERROR;
}

}

bool DnsQuery::parse(const QByteArray &data)
{
    m_record = DnsUtil::parseRecord(data);
    if (!m_record)
        return false;

    const ares_dns_record_t *record = m_record.get();

    // A response
    if ((ares_dns_record_get_flags(record) & ARES_FLAG_QR) != 0)
        return false;

    m_id = ares_dns_record_get_id(record);
    m_errorRcode = checkErrorRcode(record);

    parseOpt();
    parseQuestion();

    return true;
}

QByteArray DnsQuery::write(quint16 id) const
{
    const DnsRecordPtr copy = DnsUtil::duplicateRecord(record(), id);
    if (!copy)
        return {};

    return DnsUtil::writeRecord(copy.get());
}

void DnsQuery::parseOpt()
{
    const int optIndex = DnsUtil::optIndex(record());

    m_hasOpt = (optIndex >= 0);
    m_udpSizeMax = udpSizeMin;

    if (m_hasOpt) {
        const ares_dns_rr_t *rr =
                ares_dns_record_rr_get_const(record(), ARES_SECTION_ADDITIONAL, optIndex);

        m_udpSizeMax = qMax(m_udpSizeMax, ares_dns_rr_get_u16(rr, ARES_RR_OPT_UDP_SIZE));
    }
}

void DnsQuery::parseQuestion()
{
    const char *name = nullptr;
    ares_dns_rec_type_t type;

    if (ares_dns_record_query_get(record(), 0, &name, &type, nullptr) == ARES_SUCCESS) {
        m_type = quint16(type);
        m_name = QString::fromLatin1(name);
    } else {
        m_type = 0;
        m_name.clear();
    }
}
