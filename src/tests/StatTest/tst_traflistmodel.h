#pragma once

#include <localtimezone.h>
#include <model/traflistmodel.h>

#include "tst_stat.h"

class TrafListModelTest : public StatTest
{
    // Test interface
protected:
    void SetUp() override;

    void addMonth(const QDate &date, qint64 inBytes);
    void clearMonths();

protected:
    static constexpr qint64 appId = 1;

    StatManager m_statManager { ":memory:" };
};

void TrafListModelTest::SetUp()
{
    StatTest::SetUp();

    m_ioc.set<StatManager>(m_statManager);

    m_statManager.setUp();
}

void TrafListModelTest::addMonth(const QDate &date, qint64 inBytes)
{
    const qint32 trafTime = DateUtil::getUnixHour(DateUtil::startOfDayUTC(date).toSecsSinceEpoch());

    const QString values = QString("%1, %2, 0);").arg(trafTime).arg(inBytes);

    SqliteDb *sqliteDb = m_statManager.sqliteDb();

    ASSERT_TRUE(sqliteDb->executeStr("INSERT INTO traffic_month VALUES(" + values));
    ASSERT_TRUE(sqliteDb->executeStr(
            QString("INSERT INTO traffic_app_month VALUES(%1, ").arg(appId) + values));
}

void TrafListModelTest::clearMonths()
{
    SqliteDb *sqliteDb = m_statManager.sqliteDb();

    ASSERT_TRUE(sqliteDb->executeStr("DELETE FROM traffic_month;"));
    ASSERT_TRUE(sqliteDb->executeStr("DELETE FROM traffic_app_month;"));
}

TEST_F(TrafListModelTest, monthPeriods)
{
    constexpr int monthCount = 13;
    constexpr int emptyMonth = 5;

    for (const char *tz : { "UTC0", "EST5EDT", "CET-1CEST" }) {
        const LocalTimeZone timeZone(tz);

        // The current month differs by the time zones at its start and end
        const QDate today = QDateTime::fromSecsSinceEpoch(DateUtil::getUnixTime()).date();
        const QDate topDate(today.year(), today.month(), 1);

        clearMonths();

        for (int i = 0; i < monthCount; ++i) {
            if (i != emptyMonth) {
                addMonth(topDate.addMonths(-i), /*inBytes=*/i + 1);
            }
        }

        for (const qint64 modelAppId : { qint64(0), appId }) {
            TrafListModel model;
            model.setType(TrafUnitType::TrafMonthly);
            model.setApp({ .appId = modelAppId });
            model.reset();

            const int row = 1;
            const auto periods = model.trafficPeriods(row, monthCount - row);
            ASSERT_EQ(periods.size(), monthCount - row);

            for (int i = row; i < monthCount; ++i) {
                const TrafTimeBytes &period = periods.at(i - row);
                const qint64 unixTime = DateUtil::toUnixTime(period.trafTime);

                ASSERT_EQ(DateUtil::dateTimeUTC(unixTime).date(), topDate.addMonths(-i)) << tz;
                ASSERT_EQ(period.bytes.inBytes, (i == emptyMonth) ? 0 : i + 1) << tz << i;

                // As the table's row
                ASSERT_EQ(model.trafficRowAt(i).bytes.inBytes, period.bytes.inBytes);
            }
        }
    }
}
