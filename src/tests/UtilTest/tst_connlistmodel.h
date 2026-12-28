#pragma once

#include <googletest.h>

#include <common/fortcountry.h>
#include <model/connlistmodel.h>
#include <util/conf/conn.h>
#include <util/net/countryrange.h>

class ConnListModelTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void ConnListModelTest::SetUp() { }

void ConnListModelTest::TearDown() { }

TEST_F(ConnListModelTest, localAreaIcon)
{
    for (const quint16 country : { quint16(0), quint16(FORT_COUNTRY_UNKNOWN) }) {
        Conn conn;
        conn.country = country;

        conn.loopback = true;
        ASSERT_EQ(ConnListModel::countryIconPath(conn), ":/icons/computer.png");

        conn.loopback = false;
        conn.localNet = true;
        ASSERT_EQ(ConnListModel::countryIconPath(conn), ":/icons/hostname.png");
    }
}

TEST_F(ConnListModelTest, knownCountryIcon)
{
    Conn conn;
    conn.country = FORT_COUNTRY_CODE('U', 'S');
    conn.loopback = true;
    conn.localNet = true;

    ASSERT_EQ(ConnListModel::countryIconPath(conn), CountryRange::countryIconPath(conn.country));
}

TEST_F(ConnListModelTest, noCountryIcon)
{
    Conn conn;

    ASSERT_TRUE(ConnListModel::countryIconPath(conn).isEmpty());
}
