#pragma once

#include <googletest.h>

#include <virustotal/virustotallimiter.h>

namespace {

constexpr qint64 vtMinuteMsecs = 60 * 1000;
constexpr qint64 vtHourMsecs = 60 * vtMinuteMsecs;
constexpr qint64 vtDayMsecs = 24 * vtHourMsecs;

constexpr qint64 vtDayStart = 20000 * vtDayMsecs; // the midnight in UTC

}

class VirusTotalLimiterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void VirusTotalLimiterTest::SetUp() { }

void VirusTotalLimiterTest::TearDown() { }

TEST_F(VirusTotalLimiterTest, minuteLimit)
{
    VirusTotalLimiter limiter;

    // 4 requests by 10 seconds
    qint64 now = vtDayStart;
    for (int i = 0; i < 4; ++i) {
        ASSERT_EQ(limiter.waitMsecs(now), 0);
        limiter.addRequest(now);
        now += 10 * 1000;
    }

    ASSERT_EQ(limiter.waitMsecs(now), 20 * 1000);
    ASSERT_EQ(limiter.waitMsecs(vtDayStart + vtMinuteMsecs - 1), 1);

    // The first request is out of the minute, the second one isn't
    now = vtDayStart + vtMinuteMsecs;
    ASSERT_EQ(limiter.waitMsecs(now), 0);
    limiter.addRequest(now);
    ASSERT_EQ(limiter.waitMsecs(now), 10 * 1000);
}

TEST_F(VirusTotalLimiterTest, dayLimit)
{
    VirusTotalLimiter limiter;

    qint64 now = vtDayStart + vtHourMsecs;
    for (int i = 0; i < 500; ++i) {
        ASSERT_EQ(limiter.waitMsecs(now), 0) << i;
        limiter.addRequest(now);
        now += vtMinuteMsecs;
    }

    const qint64 nextDayStart = vtDayStart + vtDayMsecs;

    ASSERT_EQ(limiter.waitMsecs(now), nextDayStart - now);
    ASSERT_EQ(limiter.waitMsecs(nextDayStart - 1), 1);
    ASSERT_EQ(limiter.waitMsecs(nextDayStart), 0);

    limiter.addRequest(nextDayStart);
    ASSERT_EQ(limiter.waitMsecs(nextDayStart + vtMinuteMsecs), 0);
}

TEST_F(VirusTotalLimiterTest, pause)
{
    VirusTotalLimiter limiter;

    qint64 now = vtDayStart;

    for (const int minutes : { 1, 2, 4, 8, 16, 32, 60, 60 }) {
        ASSERT_EQ(limiter.waitMsecs(now), 0);

        limiter.addReply(VirusTotalReport::StatusLimitExceeded, now);
        ASSERT_EQ(limiter.waitMsecs(now), minutes * vtMinuteMsecs);

        now += minutes * vtMinuteMsecs;
    }

    // The limit isn't known
    for (const auto status :
            { VirusTotalReport::StatusError, VirusTotalReport::StatusKeyRejected }) {
        limiter.addReply(status, now);
    }
    limiter.addReply(VirusTotalReport::StatusLimitExceeded, now);
    ASSERT_EQ(limiter.waitMsecs(now), vtHourMsecs);

    // The limit isn't exceeded anymore
    for (const auto status : { VirusTotalReport::StatusFound, VirusTotalReport::StatusNotFound }) {
        limiter.addReply(status, now);
        ASSERT_EQ(limiter.waitMsecs(now), 0);

        limiter.addReply(VirusTotalReport::StatusLimitExceeded, now);
        ASSERT_EQ(limiter.waitMsecs(now), vtMinuteMsecs);
    }
}

TEST_F(VirusTotalLimiterTest, clockSetBack)
{
    VirusTotalLimiter limiter;

    const qint64 now = vtDayStart + vtHourMsecs;
    for (int i = 0; i < 500; ++i) {
        limiter.addRequest(now);
    }
    limiter.addReply(VirusTotalReport::StatusLimitExceeded, now);
    ASSERT_NE(limiter.waitMsecs(now), 0);

    // Not till the former time of the clock
    ASSERT_EQ(limiter.waitMsecs(now - vtDayMsecs), 0);
}
