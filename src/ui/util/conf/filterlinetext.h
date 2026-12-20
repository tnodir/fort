#ifndef FILTERLINETEXT_H
#define FILTERLINETEXT_H

#include <QString>

#include <functional>

class Conn;

// A rule text line of filters by their types (FORT_RULE_FILTER_TYPE_*) with their names
class FilterLineText
{
public:
    FilterLineText(const QString &text = {});

    // The connection's filters (as by addConnAddresses()) and the opposite action
    explicit FilterLineText(const Conn &conn);

    bool isEmpty() const { return m_text.isEmpty(); }

    const QString &text() const { return m_text; }

    // Adds the filter's section with its name to the text: the values are e.g. "80, 443"
    // or lines of them with comments; the equal one may have no values, e.g. "=Local_IP" (the
    // local value equals the remote one)
    void addFilter(qint8 type, const QString &values, bool isNot = false, bool isEqual = false);

    // Adds the ICMP's type or code filter, e.g. "ICMP_Type(8)": the local or remote port's values
    void addIcmpFilter(bool isCode, const QString &values, bool isNot = false);

    // Adds the connection's filters to match it, in the order of FilterEditDialog's fields: the
    // direction, protocol, remote host (by the DNS Client's answer), IP and port, local IP and port
    void addConnAddresses(const Conn &conn);

    // The connections' lines of addConnAddresses()
    static QString connsAddressesText(int count, const std::function<Conn(int index)> &connAt);

    // The values need their own lines: several lines or a comment, which ends by its line
    static bool isValuesLines(QStringView values);

    // The value as written in the text: quoted, if it has spaces or the rule text's symbols,
    // e.g. "C:\Program Files\*"
    static QString valueText(QStringView value);

private:
    void addNamedFilter(const char *name, const QString &values, bool isNot, bool isEqual);
    void addPort(qint8 type, quint16 port);

private:
    QString m_text;
};

#endif // FILTERLINETEXT_H
