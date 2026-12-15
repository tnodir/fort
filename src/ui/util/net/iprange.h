#ifndef IPRANGE_H
#define IPRANGE_H

#include <common/common_types.h>

#include "valuerange.h"

using ip4_t = quint32;

using ip4_arr_t = QVector<ip4_t>;

using Ip4Pair = ValuePair<ip4_t>;
using Ip6Pair = ValuePair<ip6_addr_t>;

using ip6_pair_arr_t = QVector<Ip6Pair>;
using ip6_arr_t = QVector<ip6_addr_t>;

class IpRange : public ValueRange
{
    Q_OBJECT

public:
    explicit IpRange(QObject *parent = nullptr);

    qint8 emptyNetMask() const { return m_emptyNetMask; }
    void setEmptyNetMask(qint8 v) { m_emptyNetMask = v; }

    const ip4_arr_t &ip4Array() const { return m_ip4Array; }
    ip4_arr_t &ip4Array() { return m_ip4Array; }

    const ip4_arr_t &pair4FromArray() const { return m_pair4FromArray; }
    ip4_arr_t &pair4FromArray() { return m_pair4FromArray; }

    const ip4_arr_t &pair4ToArray() const { return m_pair4ToArray; }
    ip4_arr_t &pair4ToArray() { return m_pair4ToArray; }

    int ip4Size() const { return m_ip4Array.size(); }
    int pair4Size() const { return m_pair4ToArray.size(); }

    ip4_t ip4At(int i) const { return m_ip4Array.at(i); }
    Ip4Pair pair4At(int i) const
    {
        return Ip4Pair { m_pair4FromArray.at(i), m_pair4ToArray.at(i) };
    }

    const ip6_arr_t &ip6Array() const { return m_ip6Array; }
    ip6_arr_t &ip6Array() { return m_ip6Array; }

    const ip6_arr_t &pair6FromArray() const { return m_pair6FromArray; }
    ip6_arr_t &pair6FromArray() { return m_pair6FromArray; }

    const ip6_arr_t &pair6ToArray() const { return m_pair6ToArray; }
    ip6_arr_t &pair6ToArray() { return m_pair6ToArray; }

    int ip6Size() const { return m_ip6Array.size(); }
    int pair6Size() const { return m_pair6ToArray.size(); }

    ip6_addr_t ip6At(int i) const { return m_ip6Array.at(i); }
    Ip6Pair pair6At(int i) const
    {
        return Ip6Pair { m_pair6FromArray.at(i), m_pair6ToArray.at(i) };
    }

    bool isEmpty() const override;

    bool checkSize() const override;
    int sizeToWrite() const override;

    void clear() override;

    void toList(QStringList &list) const override;

    bool fromList(const StringViewList &list, bool sort = true) override;

    // The lines not of an address are skipped: returns the valid ones
    StringViewList fromValidList(const StringViewList &list, bool sort = true);

    void write(ConfData &confData) const override;

private:
    enum ParseError {
        ErrorOk = 0,
        ErrorBadFormat,
        ErrorBadMaskFormat,
        ErrorBadMask,
        ErrorBadAddress,
        ErrorBadAddress2,
        ErrorBadRange,
    };

    // A bad line fails the list, unless the valid lines are collected
    bool parseList(const StringViewList &list, bool sort, StringViewList *validList);
    bool parseListLine(
            const QStringView line, RangeMap<ip4_t> &ip4RangeMap, StringViewList *validList);
    void fillArrays(const RangeMap<ip4_t> &ip4RangeMap, bool sort);

    IpRange::ParseError parseIpLine(const QStringView line, RangeMap<ip4_t> &ip4RangeMap);

    IpRange::ParseError parseIp4Address(const QStringView ip, const QStringView mask,
            RangeMap<ip4_t> &ip4RangeMap, char maskSep);

    IpRange::ParseError parseIp4AddressMask(const QStringView mask, Ip4Pair &range, char maskSep);
    IpRange::ParseError parseIp4AddressMaskFull(const QStringView mask, Ip4Pair &range);
    IpRange::ParseError parseIp4AddressMaskPrefix(const QStringView mask, Ip4Pair &range);

    IpRange::ParseError parseIp6Address(
            const QStringView ip, const QStringView &mask, char maskSep);

    IpRange::ParseError parseIp6AddressMask(
            const QStringView mask, Ip6Pair &range, bool &hasMask, char maskSep);
    IpRange::ParseError parseIp6AddressMaskFull(
            const QStringView mask, Ip6Pair &range, bool &hasMask);
    IpRange::ParseError parseIp6AddressMaskPrefix(
            const QStringView mask, Ip6Pair &range, bool &hasMask);

private:
    qint8 m_emptyNetMask = 32;

    ip4_arr_t m_ip4Array;
    ip4_arr_t m_pair4FromArray;
    ip4_arr_t m_pair4ToArray;

    ip6_arr_t m_ip6Array;
    ip6_arr_t m_pair6FromArray;
    ip6_arr_t m_pair6ToArray;
};

#endif // IPRANGE_H
