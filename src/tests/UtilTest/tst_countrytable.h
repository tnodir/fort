#pragma once

#include <googletest.h>

#include <common/fortcountry.h>
#include <util/gziputil.h>
#include <util/net/countrytablebuilder.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

class CountryTableTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void CountryTableTest::SetUp()
{
    NetUtil::windowsSockInit();
}

void CountryTableTest::TearDown()
{
    NetUtil::windowsSockCleanup();
}

namespace {

inline constexpr quint16 CC_AU = FORT_COUNTRY_CODE('A', 'U');
inline constexpr quint16 CC_CN = FORT_COUNTRY_CODE('C', 'N');
inline constexpr quint16 CC_HK = FORT_COUNTRY_CODE('H', 'K');
inline constexpr quint16 CC_SG = FORT_COUNTRY_CODE('S', 'G');
inline constexpr quint16 CC_US = FORT_COUNTRY_CODE('U', 'S');
inline constexpr quint16 CC_ZZ = FORT_COUNTRY_UNKNOWN;

// gzip of "1.0.0.0,1.0.0.255,AU\n"
const QByteArray gzipCsv("\x1F\x8B\x08\x00\x00\x00\x00\x00\x02\xFF\x33\xD4\x33\x00\x41\x1D\x43\x30"
                         "\x6D\x64\x6A\xAA\xE3\x18\xCA\x05\x00\xF7\xB5\xD1\x7B\x15\x00\x00\x00",
        35);

quint16 findCountry(const QByteArray &table, const QString &ipText)
{
    ip_addr_t ip;
    bool isIPv6 = false;

    if (!NetFormatUtil::textToIp(ipText, ip, isIPv6))
        return 0;

    return fort_country_find(
            reinterpret_cast<PCFORT_COUNTRY_TABLE>(table.constData()), &ip, isIPv6);
}

}

TEST_F(CountryTableTest, parseCode)
{
    ASSERT_EQ(CountryTableBuilder::parseCode("US"), CC_US);
    ASSERT_EQ(CountryTableBuilder::parseCode("us"), CC_US);
    ASSERT_EQ(CountryTableBuilder::parseCode("uS"), CC_US);

    ASSERT_EQ(CountryTableBuilder::parseCode(""), 0);
    ASSERT_EQ(CountryTableBuilder::parseCode("U"), 0);
    ASSERT_EQ(CountryTableBuilder::parseCode("USA"), 0);
    ASSERT_EQ(CountryTableBuilder::parseCode("U1"), 0);
    ASSERT_EQ(CountryTableBuilder::parseCode("U "), 0);
}

TEST_F(CountryTableTest, gzip)
{
    ASSERT_TRUE(GzipUtil::isGzip(gzipCsv));
    ASSERT_FALSE(GzipUtil::isGzip("1.0.0.0"));
    ASSERT_FALSE(GzipUtil::isGzip("\x1F"));

    QByteArray out;

    ASSERT_TRUE(GzipUtil::decompress(gzipCsv, out, 1024));
    ASSERT_EQ(out, "1.0.0.0,1.0.0.255,AU\n");

    // Exactly the maximum size
    ASSERT_TRUE(GzipUtil::decompress(gzipCsv, out, 21));

    // Over the maximum size
    ASSERT_FALSE(GzipUtil::decompress(gzipCsv, out, 20));
    ASSERT_GT(out.size(), 20);

    // Truncated
    ASSERT_FALSE(GzipUtil::decompress(gzipCsv.first(gzipCsv.size() - 4), out, 1024));
}

TEST_F(CountryTableTest, ip4)
{
    CountryTableBuilder builder;

    ASSERT_TRUE(builder.fromCsv("1.0.4.0,1.0.4.255,CN\r\n"
                                "\r\n"
                                "1.0.0.0,1.0.0.255,au\r\n"
                                "1.0.1.0,1.0.1.255,AU\r\n"
                                "1.0.0.128,1.0.0.200,AU\r\n"
                                "1.0.5.0,1.0.5.255,ZZ\r\n"
                                "255.255.255.0,255.255.255.255,US"));
    ASSERT_EQ(builder.errorCode(), CountryTableBuilder::ErrorOk);

    // The adjacent and overlapping ranges of a country are merged, the gaps are unknown
    ASSERT_EQ(builder.ip4Count(), 5);
    ASSERT_EQ(builder.ip6Count(), 0);

    const QByteArray table = builder.table();
    ASSERT_EQ(table.size(), FORT_COUNTRY_TABLE_SIZE(5, 0));

    ASSERT_EQ(findCountry(table, "0.255.255.255"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "1.0.0.0"), CC_AU);
    ASSERT_EQ(findCountry(table, "1.0.1.255"), CC_AU);
    ASSERT_EQ(findCountry(table, "1.0.2.0"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "1.0.4.0"), CC_CN);
    ASSERT_EQ(findCountry(table, "1.0.4.255"), CC_CN);
    ASSERT_EQ(findCountry(table, "1.0.5.0"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "255.255.254.255"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "255.255.255.255"), CC_US);
}

TEST_F(CountryTableTest, ip4FullSpace)
{
    CountryTableBuilder builder;

    // The leading unknown range needs no entry
    ASSERT_TRUE(builder.fromCsv("0.0.0.0,0.255.255.255,ZZ\n"
                                "1.0.0.0,255.255.255.255,US\n"));
    ASSERT_EQ(builder.ip4Count(), 1);

    const QByteArray table = builder.table();

    ASSERT_EQ(findCountry(table, "0.255.255.255"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "1.0.0.0"), CC_US);
    ASSERT_EQ(findCountry(table, "255.255.255.255"), CC_US);
}

TEST_F(CountryTableTest, ip6)
{
    CountryTableBuilder builder;

    // A /64 of 2 countries gets the country of its first address
    ASSERT_TRUE(
            builder.fromCsv("2001:db8::,2001:db8::7fff:ffff:ffff:ffff,AU\n"
                            "2001:db8::8000:0:0:0,2001:db8:0:1:ffff:ffff:ffff:ffff,HK\n"
                            "2001:db8:0:2::,2001:db8:0:2::ffff,SG\n"
                            "2001:db8:0:3::1,2001:db8:0:4::ffff,CN\n"
                            "ffff:ffff:ffff:ffff::1,ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff,US\n"
                            "1.0.0.0,1.0.0.255,AU\n"));
    ASSERT_EQ(builder.ip4Count(), 2);
    ASSERT_EQ(builder.ip6Count(), 6);

    const QByteArray table = builder.table();

    ASSERT_EQ(findCountry(table, "2001:db7:ffff:ffff:ffff:ffff:ffff:ffff"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "2001:db8::1"), CC_AU);
    ASSERT_EQ(findCountry(table, "2001:db8::9000:0:0:0"), CC_AU);
    ASSERT_EQ(findCountry(table, "2001:db8:0:1::5"), CC_HK);
    ASSERT_EQ(findCountry(table, "2001:db8:0:2::1"), CC_SG);
    ASSERT_EQ(findCountry(table, "2001:db8:0:2::1:0"), CC_SG);
    ASSERT_EQ(findCountry(table, "2001:db8:0:3::1"), CC_ZZ);
    ASSERT_EQ(findCountry(table, "2001:db8:0:4::1"), CC_CN);
    ASSERT_EQ(findCountry(table, "2001:db8:0:5::"), CC_ZZ);

    // The range inside the last /64 is dropped
    ASSERT_EQ(findCountry(table, "ffff:ffff:ffff:ffff::1"), CC_ZZ);

    ASSERT_EQ(findCountry(table, "1.0.0.0"), CC_AU);
}

TEST_F(CountryTableTest, gzipCsv)
{
    CountryTableBuilder builder;

    ASSERT_TRUE(builder.fromCsv(gzipCsv));
    ASSERT_EQ(builder.ip4Count(), 2);
    ASSERT_EQ(findCountry(builder.table(), "1.0.0.255"), CC_AU);

    ASSERT_FALSE(builder.fromCsv(gzipCsv.first(gzipCsv.size() - 4)));
    ASSERT_EQ(builder.errorCode(), CountryTableBuilder::ErrorGzip);
    ASSERT_EQ(builder.ip4Count(), 0);
}

TEST_F(CountryTableTest, empty)
{
    // gzip of ""
    const QByteArray gzipEmpty("\x1F\x8B\x08\x00\x00\x00\x00\x00\x02\xFF\x03\x00\x00\x00\x00\x00"
                               "\x00\x00\x00\x00",
            20);

    for (const QByteArray &csv : { QByteArray(), QByteArray("\n\r\n\n"), gzipEmpty }) {
        CountryTableBuilder builder;

        ASSERT_FALSE(builder.fromCsv(csv)) << csv.toHex().constData();
        ASSERT_EQ(builder.errorCode(), CountryTableBuilder::ErrorEmpty);
        ASSERT_EQ(builder.errorLineNo(), 0);
    }
}

TEST_F(CountryTableTest, overlap)
{
    CountryTableBuilder builder;

    ASSERT_FALSE(builder.fromCsv("1.0.0.0,1.0.0.255,AU\n"
                                 "1.0.1.0,1.0.1.255,CN\n"
                                 "1.0.0.255,1.0.0.255,US\n"));
    ASSERT_EQ(builder.errorCode(), CountryTableBuilder::ErrorOverlap);
    ASSERT_EQ(builder.errorLineNo(), 3);
    ASSERT_TRUE(builder.errorLineAndMessage().startsWith("line 3: "));
    ASSERT_EQ(builder.ip4Count(), 0);
}

TEST_F(CountryTableTest, parseErrors)
{
    const struct
    {
        const char *csv;
        int lineNo;
        CountryTableBuilder::ErrorCode code;
    } badCsvs[] = {
        { "1.0.0.0,1.0.0.255,AU\n1.0.1.0,1.0.1.255\n", 2, CountryTableBuilder::ErrorFields },
        { "1.0.0.0,1.0.0.255,AU,X\n", 1, CountryTableBuilder::ErrorFields },
        { "\n1.0.0,1.0.0.255,AU\n", 2, CountryTableBuilder::ErrorIpRange },
        { "1.0.0.0,::1,AU\n", 1, CountryTableBuilder::ErrorIpRange },
        { "1.0.0.255,1.0.0.0,AU\n", 1, CountryTableBuilder::ErrorIpRange },
        { "1.0.0.0,1.0.0.255,A1\n", 1, CountryTableBuilder::ErrorCountry },
        { " 1.0.0.0,1.0.0.255,AU\n", 1, CountryTableBuilder::ErrorIpRange },
    };

    for (const auto &bad : badCsvs) {
        CountryTableBuilder builder;

        ASSERT_FALSE(builder.fromCsv(bad.csv)) << bad.csv;
        ASSERT_EQ(builder.errorCode(), bad.code) << bad.csv;
        ASSERT_EQ(builder.errorLineNo(), bad.lineNo) << bad.csv;
    }
}
