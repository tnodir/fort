#pragma once

#include <QJsonDocument>

#include <googletest.h>

#include <util/fileutil.h>
#include <util/json/jsonfilter.h>

class JsonFilterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void JsonFilterTest::SetUp() { }

void JsonFilterTest::TearDown() { }

namespace {

QJsonDocument readJsonDoc(const QString &filePath)
{
    return QJsonDocument::fromJson(FileUtil::readFileData(filePath));
}

QStringList selectJson(const QJsonDocument &doc, const QString &filterText)
{
    JsonFilter filter;
    if (!filter.parse(filterText)) {
        return { "Bad filter" };
    }

    return filter.select(doc);
}

}

TEST_F(JsonFilterTest, parse)
{
    const QStringList validFilters = {
        "",
        "*",
        " , ",
        "web",
        "a.b, c . d",
        "a,,b",
        "prefixes[service=EC2][region = eu-*].ip_prefix",
        "a [k=v] [k2=v.2,x].b",
        "[k=v].ip",
        "*[k=].x",
    };

    for (const auto &text : validFilters) {
        ASSERT_TRUE(JsonFilter().parse(text)) << text.toStdString();
    }

    const QStringList invalidFilters = {
        ".",
        "a.",
        ".a",
        "a..b",
        "a, b.",
        "a[k]",
        "a[=v]",
        "a[k=v",
        "a]b",
        "a=b",
        "a[k=v]b",
        "a[k=v].",
    };

    for (const auto &text : invalidFilters) {
        ASSERT_FALSE(JsonFilter().parse(text)) << text.toStdString();
    }
}

TEST_F(JsonFilterTest, selectGitHub)
{
    const auto doc = readJsonDoc(":/data/github-meta.json");
    ASSERT_TRUE(doc.isObject());

    ASSERT_EQ(selectJson(doc, "web, api, git"),
            QStringList({ "192.30.252.0/22", "140.82.112.0/20", "2a0a:a440::/29", "192.30.252.0/22",
                    "20.201.28.148/32", "140.82.112.0/20", "20.201.28.151/32" }));

    ASSERT_EQ(selectJson(doc, "hooks, absent.key, ssh_keys.x"),
            QStringList({ "192.30.252.0/22", "2a0a:a440::/29" }));

    // The strings of an object at any depth
    ASSERT_EQ(selectJson(doc, "domains"), QStringList({ "*.github.com", "github.com" }));
    ASSERT_EQ(selectJson(doc, "domains.*"), QStringList({ "*.github.com", "github.com" }));

    // All strings
    ASSERT_EQ(selectJson(doc, "").size(), 13);
    ASSERT_EQ(selectJson(doc, "*").size(), 13);
    ASSERT_EQ(selectJson(doc, "web, *").size(), 13);
}

TEST_F(JsonFilterTest, selectAws)
{
    const auto doc = readJsonDoc(":/data/aws-ip-ranges.json");
    ASSERT_TRUE(doc.isObject());

    ASSERT_EQ(selectJson(doc, "prefixes.ip_prefix, ipv6_prefixes.ipv6_prefix").size(), 7);

    // The conditions are case-insensitive, chained by AND
    ASSERT_EQ(selectJson(doc, "prefixes[service=ec2][region=EU-*].ip_prefix"),
            QStringList({ "18.200.0.0/16" }));

    ASSERT_EQ(selectJson(doc, "*[service=EC2].ip_prefix"),
            QStringList({ "52.94.76.0/22", "18.200.0.0/16" }));

    // The keys of an object are sorted
    ASSERT_EQ(selectJson(doc, "*[service=EC2][region=us-*]"),
            QStringList({ "2600:1f14::/35", "us-west-2", "us-west-2", "EC2", "52.94.76.0/22",
                    "us-west-2", "us-west-2", "EC2" }));

    ASSERT_EQ(selectJson(doc, "prefixes[service=S3].ip_prefix"), QStringList({ "3.5.140.0/22" }));

    ASSERT_EQ(selectJson(doc, "prefixes[service=absent].ip_prefix"), QStringList());
}

TEST_F(JsonFilterTest, selectRootArray)
{
    const auto doc = QJsonDocument::fromJson(R"([
        { "ip": "1.1.1.1", "tags": ["dns"], "port": 53 },
        { "ip": "2.2.2.2", "tags": ["web"], "port": 443 },
        "3.3.3.3"
    ])");
    ASSERT_TRUE(doc.isArray());

    ASSERT_EQ(selectJson(doc, "ip"), QStringList({ "1.1.1.1", "2.2.2.2" }));
    ASSERT_EQ(selectJson(doc, "[port=443].ip"), QStringList({ "2.2.2.2" }));
    ASSERT_EQ(selectJson(doc, "[port=4*]"), QStringList({ "2.2.2.2", "web" }));
    ASSERT_EQ(selectJson(doc, "*"), QStringList({ "1.1.1.1", "dns", "2.2.2.2", "web", "3.3.3.3" }));
}
