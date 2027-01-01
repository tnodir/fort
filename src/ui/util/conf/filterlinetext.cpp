#include "filterlinetext.h"

#include <QStringList>

#include <common/fortconf.h>

#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

#include "conn.h"
#include "ruletextparser.h"

namespace {

// By FORT_RULE_FILTER_TYPE_*
const char *const filterNames[] = { "IP", "Port", "Local_IP", "Local_Port", "Proto", "IP_Ver",
    "Dir", "Zones", "Host", "Area", "Profile", "Act", "Opt", "Country", "Path", "TCP", "UDP" };

static_assert(std::size(filterNames) == FORT_RULE_FILTER_TYPE_LIST_OR, "Filter names mismatch");

// The ICMP's type and code are the local and remote ports' values
inline constexpr char icmpTypeFilterName[] = "ICMP_Type";
inline constexpr char icmpCodeFilterName[] = "ICMP_Code";

// e.g. "(80, 443)"; the values' lines with comments are on their own lines
QString valuesSection(const QString &values)
{
    if (values.isEmpty())
        return {};

    return FilterLineText::isValuesLines(values) ? ("(\n" + values + "\n)") : ('(' + values + ')');
}

}

FilterLineText::FilterLineText(const QString &text) : m_text(text) { }

FilterLineText::FilterLineText(const Conn &conn)
{
    addConnAddresses(conn);
    addFilter(FORT_RULE_FILTER_TYPE_ACTION, conn.blocked ? "Allow" : "Block");
}

void FilterLineText::addFilter(qint8 type, const QString &values, bool isNot, bool isEqual)
{
    addNamedFilter(filterNames[type], values, isNot, isEqual);
}

void FilterLineText::addIcmpFilter(bool isCode, const QString &values, bool isNot)
{
    const char *name = isCode ? icmpCodeFilterName : icmpTypeFilterName;

    addNamedFilter(name, values, isNot, /*isEqual=*/false);
}

void FilterLineText::addConnAddresses(const Conn &conn)
{
    addFilter(FORT_RULE_FILTER_TYPE_DIRECTION, conn.inbound ? "In" : "Out");
    addFilter(FORT_RULE_FILTER_TYPE_PROTOCOL, NetUtil::protocolName(conn.ipProto));
    addFilter(FORT_RULE_FILTER_TYPE_HOST, conn.remoteHost);
    addFilter(FORT_RULE_FILTER_TYPE_ADDRESS,
            NetFormatUtil::ipToAddressText(conn.remoteIp, conn.isIPv6));
    addPort(FORT_RULE_FILTER_TYPE_PORT, conn.remotePort);
    addFilter(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS,
            NetFormatUtil::ipToAddressText(conn.localIp, conn.isIPv6));
    addPort(FORT_RULE_FILTER_TYPE_LOCAL_PORT, conn.localPort);
}

QString FilterLineText::connsAddressesText(int count, const std::function<Conn(int index)> &connAt)
{
    QStringList list;

    for (int i = 0; i < count; ++i) {
        FilterLineText line;
        line.addConnAddresses(connAt(i));

        list << line.text();
    }

    return list.join('\n');
}

bool FilterLineText::isValuesLines(QStringView values)
{
    bool isQuoted = false;

    for (const QChar c : values) {
        if (c == '\n')
            return true;

        if (c == '"') {
            isQuoted = !isQuoted;
        } else if (c == '#' && !isQuoted) {
            return true;
        }
    }

    return false;
}

QString FilterLineText::valueText(QStringView value)
{
    const QString text = value.toString();

    return RuleTextParser::isPlainValue(value) ? text : ('"' + text + '"');
}

void FilterLineText::addNamedFilter(
        const char *name, const QString &values, bool isNot, bool isEqual)
{
    if (values.isEmpty() && !isEqual)
        return;

    if (!m_text.isEmpty()) {
        m_text += ':';
    }

    // e.g. "IP(1.1.1.1)", "!Port(80, 443)", "!=Local_IP"
    if (isNot) {
        m_text += '!';
    }
    if (isEqual) {
        m_text += '=';
    }

    m_text += QLatin1String(name);

    m_text += valuesSection(values);
}

void FilterLineText::addPort(qint8 type, quint16 port)
{
    if (port == 0)
        return; // e.g. ICMP

    addFilter(type, QString::number(port));
}
