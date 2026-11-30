#ifndef COUNTRYTABLEBUILDER_H
#define COUNTRYTABLEBUILDER_H

#include <QByteArray>
#include <QByteArrayView>
#include <QString>
#include <QVector>

#include <tuple>

// Builds the driver's FORT_COUNTRY_TABLE from the "start,end,CC" CSV, gzip or plain
class CountryTableBuilder
{
public:
    enum ErrorCode : qint8 {
        ErrorOk = 0,
        ErrorGzip,
        ErrorSize,
        ErrorFields,
        ErrorIpRange,
        ErrorCountry,
        ErrorOverlap,
        ErrorTooManyRanges,
        ErrorEmpty,
    };

    // The decompressed CSV's maximum size
    static constexpr qint64 maxCsvSize = 128 * 1024 * 1024;

    ErrorCode errorCode() const { return m_errorCode; }
    int errorLineNo() const { return m_errorLineNo; }
    QString errorLineAndMessage() const { return errorLineText(errorCode(), errorLineNo()); }

    static QString errorText(ErrorCode code);
    static QString errorLineText(ErrorCode code, int lineNo);

    int ip4Count() const { return m_ip4.starts.size(); }
    int ip6Count() const { return m_ip6.starts.size(); }

    bool fromCsv(const QByteArray &data);

    // The FORT_COUNTRY_TABLE
    QByteArray table() const;

    // A country's code by "US" or "us": 0 if it isn't two letters
    static quint16 parseCode(QByteArrayView text);

private:
    // An IPv4 address is in the lower half
    struct IpValue
    {
        quint64 hi = 0;
        quint64 lo = 0;

        bool operator<(const IpValue &o) const { return std::tie(hi, lo) < std::tie(o.hi, o.lo); }
        bool operator==(const IpValue &o) const { return std::tie(hi, lo) == std::tie(o.hi, o.lo); }

        IpValue next() const;
    };

    struct Range
    {
        quint16 code = 0;
        int lineNo = 0;
        IpValue from;
        IpValue to;
    };

    struct Ranges
    {
        QVector<Range> ip4;
        QVector<Range> ip6;
    };

    struct Entries
    {
        QVector<quint64> starts;
        QVector<quint16> codes;
    };

    void clear();

    bool setError(ErrorCode code, int lineNo = 0);

    // The decompressed CSV
    bool readCsv(const QByteArray &data, QByteArray &text);

    bool parseCsv(const QByteArray &text, Ranges &ranges);
    bool parseLine(QByteArrayView line, int lineNo, Ranges &ranges);

    static bool parseIp(QByteArrayView text, IpValue &ip, bool &isIPv6);
    static bool parseIpRange(
            QByteArrayView fromText, QByteArrayView toText, Range &range, bool &isIPv6);

    bool buildEntries(QVector<Range> &ranges, bool isIPv6, Entries &entries);

    static bool entryKey(const IpValue &start, bool isIPv6, quint64 &key);
    static void addEntry(Entries &entries, const IpValue &start, quint16 code, bool isIPv6);
    static void addRangeEntries(Entries &entries, const Range &range, bool isIPv6);

private:
    ErrorCode m_errorCode = ErrorOk;
    int m_errorLineNo = 0;

    Entries m_ip4;
    Entries m_ip6;
};

#endif // COUNTRYTABLEBUILDER_H
