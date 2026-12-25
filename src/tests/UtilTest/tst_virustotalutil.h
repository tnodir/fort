#pragma once

#include <googletest.h>

#include <virustotal/virustotalutil.h>

class VirusTotalUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void VirusTotalUtilTest::SetUp() { }

void VirusTotalUtilTest::TearDown() { }

TEST_F(VirusTotalUtilTest, foundFile)
{
    const QByteArray data = R"({"data": {"id": "01ab", "type": "file", "attributes": {
        "last_analysis_date": 1735000000,
        "last_analysis_stats": {
            "malicious": 3, "suspicious": 2, "undetected": 60, "harmless": 1,
            "timeout": 10, "confirmed-timeout": 20, "failure": 30, "type-unsupported": 40
        }}}})";

    const VirusTotalReport report = VirusTotalUtil::parseReply(200, data);

    ASSERT_EQ(report.status, VirusTotalReport::StatusFound);
    ASSERT_TRUE(report.isAnalyzed());
    ASSERT_EQ(report.maliciousCount, 3);
    ASSERT_EQ(report.suspiciousCount, 2);
    ASSERT_EQ(report.totalCount, 66);
    ASSERT_EQ(report.analysisTime, 1735000000);
    ASSERT_TRUE(report.errorText.isEmpty());
}

TEST_F(VirusTotalUtilTest, foundNotAnalyzedFile)
{
    const QList<QByteArray> dataList = {
        R"({"data": {"attributes": {"size": 1}}})",
        R"({"data": {"attributes": {"last_analysis_stats": {"malicious": 0, "timeout": 5}}}})",
    };

    for (const QByteArray &data : dataList) {
        const VirusTotalReport report = VirusTotalUtil::parseReply(200, data);

        ASSERT_EQ(report.status, VirusTotalReport::StatusFound);
        ASSERT_FALSE(report.isAnalyzed());
    }
}

TEST_F(VirusTotalUtilTest, unexpectedReply)
{
    const QList<QByteArray> dataList = {
        "",
        "<html></html>",
        "[]",
        "{}",
        R"({"data": {"type": "file"}})",
        R"({"data": {"attributes": {"last_analysis_stats": {"malicious": 0, "unde)", // interrupted
    };

    for (const QByteArray &data : dataList) {
        const VirusTotalReport report = VirusTotalUtil::parseReply(200, data);

        ASSERT_EQ(report.status, VirusTotalReport::StatusError) << data.constData();
        ASSERT_EQ(report.errorText, "HTTP 200");
    }
}

TEST_F(VirusTotalUtilTest, notFoundFile)
{
    const VirusTotalReport report = VirusTotalUtil::parseReply(
            404, R"({"error": {"code": "NotFoundError", "message": "File \"01ab\" not found"}})");

    ASSERT_EQ(report.status, VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(report.errorText.isEmpty());

    // Not about the file
    for (const QByteArray data : { "", "<html></html>", R"({"error": {"code": "NotFou)" }) {
        ASSERT_EQ(VirusTotalUtil::parseReply(404, data).status, VirusTotalReport::StatusError);
    }
}

TEST_F(VirusTotalUtilTest, errorReply)
{
    const struct
    {
        int statusCode;
        QByteArray data;
        VirusTotalReport::Status status;
        QString errorText;
    } tests[] = {
        { 0, "", VirusTotalReport::StatusNoAnswer, "" },
        { 302, "moved", VirusTotalReport::StatusError, "HTTP 302" },
        { 401, R"({"error": {"code": "WrongCredentialsError", "message": "Wrong API key"}})",
                VirusTotalReport::StatusKeyRejected, "Wrong API key" },
        { 401, "", VirusTotalReport::StatusKeyRejected, "HTTP 401" },
        { 403, R"({"error": {"code": "ForbiddenError", "message": "Not allowed"}})",
                VirusTotalReport::StatusError, "Not allowed" },
        { 429, R"({"error": {"code": "QuotaExceededError", "message": "Quota exceeded"}})",
                VirusTotalReport::StatusLimitExceeded, "Quota exceeded" },
        { 429, "", VirusTotalReport::StatusLimitExceeded, "HTTP 429" },
        { 503, "<html></html>", VirusTotalReport::StatusError, "HTTP 503" },
    };

    for (const auto &test : tests) {
        const VirusTotalReport report = VirusTotalUtil::parseReply(test.statusCode, test.data);

        ASSERT_EQ(report.status, test.status) << test.statusCode;
        ASSERT_EQ(report.errorText, test.errorText) << test.statusCode;
    }
}
