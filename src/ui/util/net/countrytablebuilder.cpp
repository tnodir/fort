#include "countrytablebuilder.h"

#include <QtEndian>

#include <algorithm>
#include <iterator>

#include <common/fortcountry.h>

#include <util/gziputil.h>

#include "netformatutil.h"

namespace {

// By the error codes after ErrorOk
inline constexpr const char *errorTexts[] = {
    "Invalid gzip data",
    "The CSV is too big",
    "Expected 3 fields: start,end,CC",
    "Invalid IP address range",
    "Invalid country code",
    "Overlaps another country's range",
    "Too many ranges",
    "No ranges",
};

static_assert(std::size(errorTexts) == CountryTableBuilder::ErrorEmpty);

// An upper case letter, 0 if it isn't a letter
char upperLetter(char c)
{
    if (c >= 'a' && c <= 'z') {
        return char(c - 'a' + 'A');
    }

    return (c >= 'A' && c <= 'Z') ? c : 0;
}

bool splitFields(QByteArrayView line, QByteArrayView (&fields)[3])
{
    const qsizetype comma1 = line.indexOf(',');
    if (comma1 < 0)
        return false;

    const qsizetype comma2 = line.indexOf(',', comma1 + 1);
    if (comma2 < 0)
        return false;

    fields[0] = line.first(comma1);
    fields[1] = line.sliced(comma1 + 1, comma2 - comma1 - 1);
    fields[2] = line.sliced(comma2 + 1);

    return !fields[2].contains(',');
}

}

CountryTableBuilder::IpValue CountryTableBuilder::IpValue::next() const
{
    return (lo == ~quint64(0)) ? IpValue { hi + 1, 0 } : IpValue { hi, lo + 1 };
}

QString CountryTableBuilder::errorText(ErrorCode code)
{
    if (code <= ErrorOk || code > ErrorEmpty)
        return {};

    return errorTexts[code - 1];
}

QString CountryTableBuilder::errorLineText(ErrorCode code, int lineNo)
{
    const QString text = errorText(code);

    if (lineNo <= 0)
        return text;

    return QString("line %1: %2").arg(QString::number(lineNo), text);
}

bool CountryTableBuilder::fromCsv(const QByteArray &data)
{
    clear();

    QByteArray text;
    if (!readCsv(data, text))
        return false;

    Ranges ranges;
    if (!parseCsv(text, ranges))
        return false;

    if (ranges.ip4.isEmpty() && ranges.ip6.isEmpty()) {
        return setError(ErrorEmpty);
    }

    return buildEntries(ranges.ip4, /*isIPv6=*/false, m_ip4)
            && buildEntries(ranges.ip6, /*isIPv6=*/true, m_ip6);
}

QByteArray CountryTableBuilder::table() const
{
    const int ip4N = m_ip4.starts.size();
    const int ip6N = m_ip6.starts.size();

    QByteArray buf(FORT_COUNTRY_TABLE_SIZE(ip4N, ip6N), Qt::Uninitialized);

    auto table = reinterpret_cast<PFORT_COUNTRY_TABLE>(buf.data());
    table->ip4_n = ip4N;
    table->ip6_n = ip6N;

    FORT_COUNTRY_ARRAYS arrays;
    fort_country_table_arrays(table, &arrays);

    std::copy(m_ip6.starts.begin(), m_ip6.starts.end(), arrays.ip6_starts);
    std::transform(m_ip4.starts.begin(), m_ip4.starts.end(), arrays.ip4_starts,
            [](quint64 start) { return quint32(start); });
    std::copy(m_ip6.codes.begin(), m_ip6.codes.end(), arrays.ip6_codes);
    std::copy(m_ip4.codes.begin(), m_ip4.codes.end(), arrays.ip4_codes);

    return buf;
}

quint16 CountryTableBuilder::parseCode(QByteArrayView text)
{
    if (text.size() != 2)
        return 0;

    const char c1 = upperLetter(text[0]);
    const char c2 = upperLetter(text[1]);

    return (c1 != 0 && c2 != 0) ? FORT_COUNTRY_CODE(c1, c2) : 0;
}

void CountryTableBuilder::clear()
{
    m_errorCode = ErrorOk;
    m_errorLineNo = 0;

    m_ip4 = {};
    m_ip6 = {};
}

bool CountryTableBuilder::setError(ErrorCode code, int lineNo)
{
    m_errorCode = code;
    m_errorLineNo = lineNo;

    m_ip4 = {};
    m_ip6 = {};

    return false;
}

bool CountryTableBuilder::readCsv(const QByteArray &data, QByteArray &text)
{
    if (GzipUtil::isGzip(data)) {
        if (GzipUtil::decompress(data, text, maxCsvSize))
            return true;

        return setError((text.size() > maxCsvSize) ? ErrorSize : ErrorGzip);
    }

    if (data.size() > maxCsvSize) {
        return setError(ErrorSize);
    }

    text = data;

    return true;
}

bool CountryTableBuilder::parseCsv(const QByteArray &text, Ranges &ranges)
{
    const QByteArrayView view(text);

    int lineNo = 0;
    qsizetype pos = 0;

    while (pos < view.size()) {
        qsizetype end = view.indexOf('\n', pos);
        if (end < 0) {
            end = view.size();
        }

        QByteArrayView line = view.sliced(pos, end - pos);
        if (line.endsWith('\r')) {
            line = line.chopped(1);
        }

        pos = end + 1;
        ++lineNo;

        if (!line.isEmpty() && !parseLine(line, lineNo, ranges))
            return false;
    }

    return true;
}

bool CountryTableBuilder::parseLine(QByteArrayView line, int lineNo, Ranges &ranges)
{
    QByteArrayView fields[3];
    if (!splitFields(line, fields)) {
        return setError(ErrorFields, lineNo);
    }

    Range range;
    range.lineNo = lineNo;

    bool isIPv6 = false;
    if (!parseIpRange(fields[0], fields[1], range, isIPv6)) {
        return setError(ErrorIpRange, lineNo);
    }

    range.code = parseCode(fields[2]);
    if (range.code == 0) {
        return setError(ErrorCountry, lineNo);
    }

    (isIPv6 ? ranges.ip6 : ranges.ip4).append(range);

    return true;
}

bool CountryTableBuilder::parseIp(QByteArrayView text, IpValue &ip, bool &isIPv6)
{
    const QString ipText = QString::fromLatin1(text.data(), text.size());

    bool ok = false;

    isIPv6 = text.contains(':');
    if (isIPv6) {
        const ip6_addr_t ip6 = NetFormatUtil::textToIp6(ipText, &ok);
        ip.hi = qFromBigEndian<quint64>(ip6.data);
        ip.lo = qFromBigEndian<quint64>(ip6.data + 8);
    } else {
        ip.hi = 0;
        ip.lo = NetFormatUtil::textToIp4(ipText, &ok);
    }

    return ok;
}

bool CountryTableBuilder::parseIpRange(
        QByteArrayView fromText, QByteArrayView toText, Range &range, bool &isIPv6)
{
    bool toIsIPv6 = false;
    if (!parseIp(fromText, range.from, isIPv6) || !parseIp(toText, range.to, toIsIPv6))
        return false;

    return isIPv6 == toIsIPv6 && !(range.to < range.from);
}

bool CountryTableBuilder::buildEntries(QVector<Range> &ranges, bool isIPv6, Entries &entries)
{
    if (ranges.isEmpty())
        return true;

    std::stable_sort(ranges.begin(), ranges.end(),
            [](const Range &a, const Range &b) { return a.from < b.from; });

    Range cur = ranges.first();

    for (const Range &range : std::as_const(ranges)) {
        if (cur.to < range.from) {
            addRangeEntries(entries, cur, isIPv6);
            cur = range;
            continue;
        }

        if (range.code != cur.code) {
            return setError(ErrorOverlap, range.lineNo);
        }

        if (cur.to < range.to) {
            cur.to = range.to;
        }
    }

    addRangeEntries(entries, cur, isIPv6);

    if (entries.starts.size() > FORT_COUNTRY_RANGE_MAX) {
        return setError(ErrorTooManyRanges);
    }

    return true;
}

bool CountryTableBuilder::entryKey(const IpValue &start, bool isIPv6, quint64 &key)
{
    if (!isIPv6 || start.lo == 0) {
        key = isIPv6 ? start.hi : start.lo;
        return true;
    }

    // A range starting inside a /64 starts the table's entry at the next /64:
    // the /64 gets the country of its first address
    key = start.hi + 1;

    return key != 0;
}

void CountryTableBuilder::addEntry(
        Entries &entries, const IpValue &start, quint16 code, bool isIPv6)
{
    quint64 key;
    if (!entryKey(start, isIPv6, key))
        return;

    // The later range of the same start covers it
    if (!entries.starts.isEmpty() && entries.starts.last() == key) {
        entries.starts.removeLast();
        entries.codes.removeLast();
    }

    const quint16 lastCode = entries.codes.isEmpty() ? FORT_COUNTRY_UNKNOWN : entries.codes.last();
    if (code == lastCode)
        return;

    entries.starts.append(key);
    entries.codes.append(code);
}

void CountryTableBuilder::addRangeEntries(Entries &entries, const Range &range, bool isIPv6)
{
    addEntry(entries, range.from, range.code, isIPv6);

    const IpValue maxIp = isIPv6 ? IpValue { ~quint64(0), ~quint64(0) } : IpValue { 0, 0xFFFFFFFF };
    if (range.to == maxIp)
        return;

    // The gap till the next range
    addEntry(entries, range.to.next(), FORT_COUNTRY_UNKNOWN, isIPv6);
}
