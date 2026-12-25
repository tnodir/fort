#pragma once

#include <QTemporaryDir>

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <virustotal/virustotalcache.h>

namespace {

constexpr qint64 vtCheckTime = 1735000000;
constexpr qint64 vtDaySecs = 24 * 60 * 60;

VirusTotalReport foundReport(qint64 checkTime = vtCheckTime)
{
    VirusTotalReport report;
    report.status = VirusTotalReport::StatusFound;
    report.maliciousCount = 3;
    report.suspiciousCount = 2;
    report.totalCount = 66;
    report.analysisTime = 1734000000;
    report.checkTime = checkTime;

    return report;
}

VirusTotalReport statusReport(VirusTotalReport::Status status, qint64 checkTime = vtCheckTime)
{
    VirusTotalReport report;
    report.status = status;
    report.checkTime = checkTime;

    return report;
}

bool hasReport(const VirusTotalCache &cache, const QByteArray &contentHash, qint64 unixTime)
{
    VirusTotalReport report;
    return cache.loadReport(contentHash, unixTime, report);
}

int reportCount(const VirusTotalCache &cache)
{
    return DbQuery(cache.sqliteDb()).sql("SELECT count(*) FROM report;").execute().toInt();
}

}

class VirusTotalCacheTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void VirusTotalCacheTest::SetUp()
{
    Q_INIT_RESOURCE(virustotal_migrations);
}

void VirusTotalCacheTest::TearDown() { }

TEST_F(VirusTotalCacheTest, reportFields)
{
    const QTemporaryDir dir;
    const QString filePath = dir.filePath("virustotal.db");

    {
        VirusTotalCache cache(filePath);
        ASSERT_TRUE(cache.setUp());
        ASSERT_TRUE(cache.saveReport("a", foundReport()));
    }

    // After the restart
    VirusTotalCache cache(filePath);
    ASSERT_TRUE(cache.setUp());

    VirusTotalReport report;
    ASSERT_FALSE(cache.loadReport("b", vtCheckTime, report));
    ASSERT_TRUE(cache.loadReport("a", vtCheckTime, report));

    ASSERT_EQ(report.status, VirusTotalReport::StatusFound);
    ASSERT_EQ(report.maliciousCount, 3);
    ASSERT_EQ(report.suspiciousCount, 2);
    ASSERT_EQ(report.totalCount, 66);
    ASSERT_EQ(report.analysisTime, 1734000000);
    ASSERT_EQ(report.checkTime, vtCheckTime);
}

TEST_F(VirusTotalCacheTest, validPeriod)
{
    VirusTotalCache cache(":memory:");
    ASSERT_TRUE(cache.setUp());

    const struct
    {
        QByteArray contentHash;
        VirusTotalReport report;
        int days;
    } tests[] = {
        { "found", foundReport(), 7 },
        { "not analyzed", statusReport(VirusTotalReport::StatusFound), 1 },
        { "not found", statusReport(VirusTotalReport::StatusNotFound), 1 },
    };

    for (const auto &test : tests) {
        const QByteArray &hash = test.contentHash;
        const qint64 expireTime = vtCheckTime + test.days * vtDaySecs;

        ASSERT_TRUE(cache.saveReport(hash, test.report));

        ASSERT_FALSE(hasReport(cache, hash, vtCheckTime - 1)) << hash.constData();
        ASSERT_TRUE(hasReport(cache, hash, vtCheckTime)) << hash.constData();
        ASSERT_TRUE(hasReport(cache, hash, expireTime - 1)) << hash.constData();
        ASSERT_FALSE(hasReport(cache, hash, expireTime)) << hash.constData();
    }
}

TEST_F(VirusTotalCacheTest, errorsNotSaved)
{
    VirusTotalCache cache(":memory:");
    ASSERT_TRUE(cache.setUp());

    ASSERT_TRUE(cache.saveReport("a", foundReport()));

    for (const auto status : { VirusTotalReport::StatusNone, VirusTotalReport::StatusKeyRejected,
                 VirusTotalReport::StatusLimitExceeded, VirusTotalReport::StatusError }) {
        ASSERT_FALSE(cache.saveReport("a", statusReport(status)));
        ASSERT_FALSE(cache.saveReport("b", statusReport(status)));
    }

    VirusTotalReport report;
    ASSERT_TRUE(cache.loadReport("a", vtCheckTime, report));
    ASSERT_EQ(report.status, VirusTotalReport::StatusFound);

    ASSERT_EQ(reportCount(cache), 1);
}

TEST_F(VirusTotalCacheTest, outdatedReportsDeleted)
{
    VirusTotalCache cache(":memory:");
    ASSERT_TRUE(cache.setUp());

    ASSERT_TRUE(cache.saveReport("a", statusReport(VirusTotalReport::StatusNotFound)));
    ASSERT_TRUE(cache.saveReport("b", foundReport()));
    ASSERT_EQ(reportCount(cache), 2);

    // The same file's report is replaced
    ASSERT_TRUE(cache.saveReport("b", foundReport(vtCheckTime + 1)));
    ASSERT_EQ(reportCount(cache), 2);

    // The unknown file's one is expired
    const qint64 nextDayTime = vtCheckTime + vtDaySecs;
    ASSERT_TRUE(cache.saveReport("c", foundReport(nextDayTime)));
    ASSERT_EQ(reportCount(cache), 2);
    ASSERT_TRUE(hasReport(cache, "b", nextDayTime));

    // The clock is set back
    ASSERT_TRUE(cache.saveReport("d", foundReport(vtCheckTime)));
    ASSERT_EQ(reportCount(cache), 1);
    ASSERT_TRUE(hasReport(cache, "d", vtCheckTime));
}
