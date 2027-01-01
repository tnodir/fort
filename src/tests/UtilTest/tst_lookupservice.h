#pragma once

#include <googletest.h>

#include <user/iniuser.h>
#include <util/net/lookupservice.h>

class LookupServiceTest : public Test
{
protected:
    static QByteArray encodedUrl(const QString &url, const QString &value);
};

QByteArray LookupServiceTest::encodedUrl(const QString &url, const QString &value)
{
    return LookupService::fromText("Test|" + url).valueUrl(value).toEncoded();
}

TEST_F(LookupServiceTest, fromText)
{
    const auto service = LookupService::fromText(" My IP | https://a.test/?q={ip}&s=a|b ");

    ASSERT_TRUE(service.isValid());
    ASSERT_EQ(service.name, "My IP");
    ASSERT_EQ(service.url, "https://a.test/?q={ip}&s=a|b");
    ASSERT_EQ(service.type, LookupService::TypeIp);

    ASSERT_EQ(LookupService::fromText("H|http://a.test/{host}").type, LookupService::TypeHost);
    ASSERT_EQ(LookupService::fromText("P|HTTPS://a.test/{port}").type, LookupService::TypePort);
}

TEST_F(LookupServiceTest, invalid)
{
    for (const char *text : {
                 "",
                 "https://a.test/{ip}", // no name
                 "|https://a.test/{ip}",
                 "No placeholder|https://a.test/",
                 "Unknown|https://a.test/{sha256}",
                 "Two|https://a.test/{ip}/{port}",
                 "File|file:///C:/Windows/{host}",
                 "Scheme|ms-settings:{host}",
                 "Value as scheme|{host}://a.test/",
                 "Path|C:\\{host}",
         }) {
        const auto service = LookupService::fromText(text);

        EXPECT_FALSE(service.isValid()) << text;
        EXPECT_TRUE(service.valueUrl("1").isEmpty()) << text;
    }
}

TEST_F(LookupServiceTest, valueUrl)
{
    ASSERT_EQ(encodedUrl("https://a.test/?q={ip}", "8.8.8.8"), "https://a.test/?q=8.8.8.8");
    ASSERT_EQ(encodedUrl("https://a.test/?q={ip}", "2001:db8::1"),
            "https://a.test/?q=2001%3Adb8%3A%3A1");
    ASSERT_EQ(encodedUrl("https://a.test/{port}/x/{port}", "443"), "https://a.test/443/x/443");

    // The value can't add to the URL's parts
    ASSERT_EQ(encodedUrl("https://a.test/{host}?s=1", "a/../b?c=d&e#f%20{ip}"),
            "https://a.test/a%2F..%2Fb%3Fc%3Dd%26e%23f%2520%7Bip%7D?s=1");

    ASSERT_TRUE(encodedUrl("https://a.test/{host}", "").isEmpty());
}

TEST_F(LookupServiceTest, fromTexts)
{
    const auto services =
            LookupService::fromTexts({ "", "Bad|ftp://a.test/{ip}", "Good|https://a.test/{ip}" });

    ASSERT_EQ(services.size(), 1);
    ASSERT_EQ(services.first().name, "Good");
}

TEST_F(LookupServiceTest, defaultServices)
{
    const QStringList texts = IniUser::lookupServicesDefault();

    ASSERT_EQ(LookupService::fromTexts(texts).size(), texts.size());
}
