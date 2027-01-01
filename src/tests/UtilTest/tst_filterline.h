#pragma once

#include <googletest.h>

#include <common/fortconf.h>

#include <util/conf/confbuffer.h>
#include <util/conf/conn.h>
#include <util/conf/filterline.h>
#include <util/conf/filterlinetext.h>
#include <util/conf/ruletextparser.h>
#include <util/net/netformatutil.h>

class FilterLineTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

protected:
    void checkFilter(
            const FilterLine &line, qint8 type, const QStringList &values, bool isNot = false);
};

void FilterLineTest::SetUp() { }

void FilterLineTest::TearDown() { }

void FilterLineTest::checkFilter(
        const FilterLine &line, qint8 type, const QStringList &values, bool isNot)
{
    const RuleFilter *filter = line.filter(type);
    ASSERT_NE(filter, nullptr);
    ASSERT_EQ(filter->isNot, isNot);

    QStringList filterValues;
    for (const QStringView value : filter->values) {
        filterValues << value.toString();
    }

    ASSERT_EQ(filterValues, values);
}

TEST_F(FilterLineTest, parse)
{
    FilterLine line;
    ASSERT_TRUE(line.parse());
    ASSERT_EQ(line.filter(FORT_RULE_FILTER_TYPE_ADDRESS), nullptr);

    FilterLine line2("act(drop):dir(in):port(53):ip(1.1.1.1)");
    ASSERT_TRUE(line2.parse());

    checkFilter(line2, FORT_RULE_FILTER_TYPE_ADDRESS, { "1.1.1.1" });
    checkFilter(line2, FORT_RULE_FILTER_TYPE_PORT, { "53" });
    checkFilter(line2, FORT_RULE_FILTER_TYPE_DIRECTION, { "in" });
    checkFilter(line2, FORT_RULE_FILTER_TYPE_ACTION, { "drop" });
    ASSERT_EQ(line2.filter(FORT_RULE_FILTER_TYPE_PROTOCOL), nullptr);

    FilterLine line3("!(1.1.1.1, [::1]):!80");
    ASSERT_TRUE(line3.parse());

    checkFilter(line3, FORT_RULE_FILTER_TYPE_ADDRESS, { "1.1.1.1", "[::1]" }, /*isNot=*/true);
    checkFilter(line3, FORT_RULE_FILTER_TYPE_PORT, { "80" }, /*isNot=*/true);

    FilterLine line4("1.1.1.1:(");
    ASSERT_FALSE(line4.parse());
    ASSERT_EQ(line4.filter(FORT_RULE_FILTER_TYPE_ADDRESS), nullptr);
}

TEST_F(FilterLineTest, singleLine)
{
    FilterLine line;
    ASSERT_TRUE(line.parse());
    ASSERT_TRUE(line.isSingleLine());

    FilterLine line2("Port(80)");
    ASSERT_TRUE(line2.parse());
    ASSERT_TRUE(line2.isSingleLine());

    FilterLine line3("Host(\na.com\n):Port(80, 443)");
    ASSERT_TRUE(line3.parse());
    ASSERT_TRUE(line3.isSingleLine());

    // Lines of filters
    FilterLine line4("Host(\na.com\n)\nPort(80)");
    ASSERT_TRUE(line4.parse());
    ASSERT_FALSE(line4.isSingleLine());

    FilterLine line5("Host(\na.com\n)\n;\nPort(80)");
    ASSERT_TRUE(line5.parse());
    ASSERT_FALSE(line5.isSingleLine());
}

TEST_F(FilterLineTest, extraFilter)
{
    const auto extraType = [](const QString &text) -> int {
        FilterLine line(text);
        if (!line.parse() || !line.isSingleLine())
            return -2;

        const RuleFilter *filter = line.extraFilter();
        return filter ? filter->type : FORT_RULE_FILTER_TYPE_INVALID;
    };

    // All the filters are given by their types
    for (const char *text : { "", "80", "Port(80)", "1.1.1.1:80", "Dir(Out):Proto(TCP):Port(443)",
                 "!{Port(80)}:Act(Allow)", "Dir(In):=Local_Port" }) {
        ASSERT_EQ(extraType(text), FORT_RULE_FILTER_TYPE_INVALID) << text;
    }

    ASSERT_EQ(extraType("tcp(443)"), FORT_RULE_FILTER_TYPE_PORT_TCP);
    ASSERT_EQ(extraType("tcp(443):Act(Allow)"), FORT_RULE_FILTER_TYPE_PORT_TCP);
    ASSERT_EQ(extraType("1.1.1.1:!udp(53)"), FORT_RULE_FILTER_TYPE_PORT_UDP);

    // The repeated type
    ASSERT_EQ(extraType("Port(80):Port(443)"), FORT_RULE_FILTER_TYPE_PORT);

    // The nested lists
    ASSERT_EQ(extraType("{Port(80)\nPort(443)}:Act(Allow)"), FORT_RULE_FILTER_TYPE_LIST_OR);
    ASSERT_EQ(extraType("{Dir(In):Port(80)}"), FORT_RULE_FILTER_TYPE_LIST_OR);
}

TEST_F(FilterLineTest, valuesLines)
{
    FilterLineText text;
    text.addFilter(FORT_RULE_FILTER_TYPE_HOST, "# CDN (old)\na.com\n\nb.com # main");
    text.addFilter(FORT_RULE_FILTER_TYPE_ADDRESS, "1.1.1.1 # DNS");
    text.addFilter(FORT_RULE_FILTER_TYPE_PORT, "80, 443");
    text.addFilter(FORT_RULE_FILTER_TYPE_ACTION, "Allow");
    ASSERT_EQ(text.text(),
            "Host(\n# CDN (old)\na.com\n\nb.com # main\n):IP(\n1.1.1.1 # DNS\n)"
            ":Port(80, 443):Act(Allow)");

    ASSERT_TRUE(ConfBuffer().validateRuleText(text.text()));

    FilterLine line(text);
    ASSERT_TRUE(line.parse());
    ASSERT_TRUE(line.isSingleLine());

    checkFilter(line, FORT_RULE_FILTER_TYPE_HOST, { "a.com", "b.com" });
    checkFilter(line, FORT_RULE_FILTER_TYPE_ADDRESS, { "1.1.1.1" });
    checkFilter(line, FORT_RULE_FILTER_TYPE_ACTION, { "Allow" });

    ASSERT_EQ(FilterLine::valuesLines(line.filter(FORT_RULE_FILTER_TYPE_HOST)),
            "# CDN (old)\na.com\n\nb.com # main");
    ASSERT_EQ(FilterLine::valuesLines(line.filter(FORT_RULE_FILTER_TYPE_ADDRESS)), "1.1.1.1 # DNS");
    ASSERT_EQ(FilterLine::valuesLines(line.filter(FORT_RULE_FILTER_TYPE_PORT)), "80\n443");
    ASSERT_EQ(FilterLine::valuesLines(nullptr), QString());
}

TEST_F(FilterLineTest, connText)
{
    Conn conn;
    conn.ipProto = 6; // TCP
    conn.localPort = 50000;
    conn.remotePort = 443;
    conn.localIp.v4 = NetFormatUtil::textToIp4("192.168.1.2");
    conn.remoteIp.v4 = NetFormatUtil::textToIp4("1.1.1.1");

    FilterLineText line(conn);
    ASSERT_EQ(line.text(),
            "Dir(Out):Proto(TCP):IP(1.1.1.1):Port(443):Local_IP(192.168.1.2)"
            ":Local_Port(50000):Act(Block)");

    conn.blocked = true;

    FilterLineText line2(conn);
    ASSERT_EQ(line2.text(),
            "Dir(Out):Proto(TCP):IP(1.1.1.1):Port(443):Local_IP(192.168.1.2)"
            ":Local_Port(50000):Act(Allow)");
    ASSERT_TRUE(FilterLine(line2).parse());
}

TEST_F(FilterLineTest, connAddressesText)
{
    Conn conn;
    conn.ipProto = 6; // TCP
    conn.localPort = 50000;
    conn.remotePort = 443;
    conn.localIp.v4 = NetFormatUtil::textToIp4("192.168.1.2");
    conn.remoteIp.v4 = NetFormatUtil::textToIp4("1.1.1.1");

    FilterLineText line;
    line.addConnAddresses(conn);
    ASSERT_EQ(line.text(),
            "Dir(Out):Proto(TCP):IP(1.1.1.1):Port(443):Local_IP(192.168.1.2)"
            ":Local_Port(50000)");
    ASSERT_TRUE(FilterLine(line).parse());

    conn.isIPv6 = true;
    conn.inbound = true;
    conn.ipProto = 58; // ICMPv6
    conn.localPort = 0;
    conn.remotePort = 0;
    conn.localIp.v6 = NetFormatUtil::textToIp6("fe80::1");
    conn.remoteIp.v6 = NetFormatUtil::textToIp6("fe80::2");

    FilterLineText line2;
    line2.addConnAddresses(conn);
    ASSERT_EQ(line2.text(), "Dir(In):Proto(ICMPv6):IP([fe80::2]):Local_IP([fe80::1])");

    conn.inbound = false;
    conn.remoteHost = "example.com";

    FilterLineText line3;
    line3.addConnAddresses(conn);
    ASSERT_EQ(line3.text(),
            "Dir(Out):Proto(ICMPv6):Host(example.com):IP([fe80::2]):Local_IP([fe80::1])");

    FilterLine filterLine(line3);
    ASSERT_TRUE(filterLine.parse());

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_HOST, { "example.com" });
}

TEST_F(FilterLineTest, equalText)
{
    FilterLineText line;
    line.addFilter(FORT_RULE_FILTER_TYPE_PROTOCOL, "TCP");
    line.addFilter(
            FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, QString(), /*isNot=*/true, /*isEqual=*/true);
    line.addFilter(FORT_RULE_FILTER_TYPE_LOCAL_PORT, QString(), /*isNot=*/false, /*isEqual=*/true);
    line.addFilter(FORT_RULE_FILTER_TYPE_ACTION, "Allow");
    ASSERT_EQ(line.text(), "Proto(TCP):!=Local_IP:=Local_Port:Act(Allow)");

    ASSERT_TRUE(ConfBuffer().validateRuleText(line.text()));

    FilterLine filterLine(line);
    ASSERT_TRUE(filterLine.parse());

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, {}, /*isNot=*/true);
    ASSERT_TRUE(filterLine.filter(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS)->equalValues);

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_LOCAL_PORT, {});
    ASSERT_TRUE(filterLine.filter(FORT_RULE_FILTER_TYPE_LOCAL_PORT)->equalValues);

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_ACTION, { "Allow" });
}

TEST_F(FilterLineTest, equalTextAtLineStart)
{
    FilterLineText line;
    line.addFilter(FORT_RULE_FILTER_TYPE_LOCAL_PORT, QString(), /*isNot=*/true, /*isEqual=*/true);
    line.addFilter(FORT_RULE_FILTER_TYPE_ACTION, "Block");
    ASSERT_EQ(line.text(), "!=Local_Port:Act(Block)");

    ASSERT_TRUE(ConfBuffer().validateRuleText(line.text()));

    FilterLine filterLine(line);
    ASSERT_TRUE(filterLine.parse());
    ASSERT_TRUE(filterLine.isSingleLine());

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_LOCAL_PORT, {}, /*isNot=*/true);
    ASSERT_TRUE(filterLine.filter(FORT_RULE_FILTER_TYPE_LOCAL_PORT)->equalValues);

    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_ACTION, { "Block" });
}

TEST_F(FilterLineTest, hostText)
{
    FilterLineText line;
    line.addFilter(FORT_RULE_FILTER_TYPE_HOST, "example.com, *.cdn.net", /*isNot=*/true);
    line.addFilter(FORT_RULE_FILTER_TYPE_PORT, "443");
    line.addFilter(FORT_RULE_FILTER_TYPE_ACTION, "Block");
    ASSERT_EQ(line.text(), "!Host(example.com, *.cdn.net):Port(443):Act(Block)");

    ASSERT_TRUE(ConfBuffer().validateRuleText(line.text()));

    FilterLine filterLine(line);
    ASSERT_TRUE(filterLine.parse());

    checkFilter(
            filterLine, FORT_RULE_FILTER_TYPE_HOST, { "example.com", "*.cdn.net" }, /*isNot=*/true);
    checkFilter(filterLine, FORT_RULE_FILTER_TYPE_PORT, { "443" });
}

TEST_F(FilterLineTest, valueText)
{
    const QStringList plainValues = { "**\\ssh.exe", "C/a.exe", "[::1]", "[fe80::1]/64",
        "[::1]-[::2]", "1.1.1.1-1.1.1.2", "*.cdn.net", "Allow" };

    for (const QString &value : plainValues) {
        ASSERT_EQ(FilterLineText::valueText(value), value);
    }

    const QStringList quotedValues = { "C:\\a.exe", "a b", "a,b", "a(1)", "a#b", "a;b", "[::1",
        "::1]", "[[::1]]", QString("a") + QChar(0x2192) + "b" };

    for (const QString &value : quotedValues) {
        ASSERT_EQ(FilterLineText::valueText(value), '"' + value + '"');
    }
}

TEST_F(FilterLineTest, quotedValuesText)
{
    const QString paths = "\"C:\\Program Files (x86)\\App\\*.exe\", **\\ssh.exe, \"C:\\a#b.exe\"";

    FilterLineText text;
    text.addFilter(FORT_RULE_FILTER_TYPE_HOST, "# \"CDN\" (old)\n\"a.com\"");
    text.addFilter(FORT_RULE_FILTER_TYPE_ADDRESS, "[::1]/128\n1.1.1.1");
    text.addFilter(FORT_RULE_FILTER_TYPE_PORT, "80, 443");
    text.addFilter(FORT_RULE_FILTER_TYPE_PATH, paths, /*isNot=*/true);
    text.addFilter(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, "[fe80::1]");
    text.addFilter(FORT_RULE_FILTER_TYPE_ACTION, "Allow");
    ASSERT_EQ(text.text(),
            "Host(\n# \"CDN\" (old)\n\"a.com\"\n):IP(\n[::1]/128\n1.1.1.1\n):Port(80, 443)"
            ":!Path("
                    + paths + "):Local_IP([fe80::1]):Act(Allow)");

    ASSERT_TRUE(ConfBuffer().validateRuleText(text.text()));

    FilterLine line(text);
    ASSERT_TRUE(line.parse());
    ASSERT_TRUE(line.isSingleLine());

    checkFilter(line, FORT_RULE_FILTER_TYPE_HOST, { "a.com" });
    checkFilter(line, FORT_RULE_FILTER_TYPE_PATH,
            { "C:\\Program Files (x86)\\App\\*.exe", "**\\ssh.exe", "C:\\a#b.exe" },
            /*isNot=*/true);

    // The fields' text, as by FilterEditDialog
    const auto areaValues = [&](qint8 type) { return FilterLine::valuesLines(line.filter(type)); };
    const auto editValues = [&](qint8 type) {
        return FilterLine::joinValues(line.filter(type), u", ");
    };

    FilterLineText fieldsText;
    fieldsText.addFilter(FORT_RULE_FILTER_TYPE_HOST, areaValues(FORT_RULE_FILTER_TYPE_HOST));
    fieldsText.addFilter(FORT_RULE_FILTER_TYPE_ADDRESS, areaValues(FORT_RULE_FILTER_TYPE_ADDRESS));
    fieldsText.addFilter(FORT_RULE_FILTER_TYPE_PORT, editValues(FORT_RULE_FILTER_TYPE_PORT));
    fieldsText.addFilter(
            FORT_RULE_FILTER_TYPE_PATH, editValues(FORT_RULE_FILTER_TYPE_PATH), /*isNot=*/true);
    fieldsText.addFilter(
            FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS, editValues(FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS));
    fieldsText.addFilter(FORT_RULE_FILTER_TYPE_ACTION, editValues(FORT_RULE_FILTER_TYPE_ACTION));
    ASSERT_EQ(fieldsText.text(), text.text());
}
