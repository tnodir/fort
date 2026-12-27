#pragma once

#include <QDebug>

#include <googletest.h>

#include <util/stringutil.h>

class StringUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void StringUtilTest::SetUp() { }

void StringUtilTest::TearDown() { }

TEST_F(StringUtilTest, multiString)
{
    const QStringList list = { "1", "22", "333" };

    QByteArray buffer;
    ASSERT_TRUE(StringUtil::buildMultiString(buffer, list));
    ASSERT_EQ(StringUtil::parseMultiString(buffer), list);
}

TEST_F(StringUtilTest, multiStringBad)
{
    QByteArray buffer;
    ASSERT_FALSE(StringUtil::buildMultiString(buffer, { "1", "", "2" }));
}

TEST_F(StringUtilTest, removeLines)
{
    const auto removeLines = [](QString text, const QStringList &lines) {
        return StringUtil::removeLines(text, lines) ? text : QString("not removed");
    };

    ASSERT_EQ(removeLines("1\n2\n3\n", { "1" }), "2\n3\n");
    ASSERT_EQ(removeLines("1\n2\n3\n", { "2" }), "1\n3\n");
    ASSERT_EQ(removeLines("1\n2\n3", { "3" }), "1\n2");
    ASSERT_EQ(removeLines("1\n \t2 \n3", { "2" }), "1\n3");
    ASSERT_EQ(removeLines("1\n2\n3\n2\n4", { "2", "4", "5" }), "1\n3");
    ASSERT_EQ(removeLines("1", { "1" }), "");
}

TEST_F(StringUtilTest, removeLinesNone)
{
    const QString oldText("1\n 22 \n\n3\n");

    QString text = oldText;
    ASSERT_FALSE(StringUtil::removeLines(text, { "2", "4" }));
    ASSERT_EQ(text, oldText);
}

TEST_F(StringUtilTest, textWithDetails)
{
    ASSERT_EQ(StringUtil::textWithDetails("Zones", "2^1"), "Zones (2^1)");
    ASSERT_EQ(StringUtil::textWithDetails("Zones", QString()), "Zones");

    ASSERT_EQ(StringUtil::textWithCount("Groups", 2), "Groups (2)");
    ASSERT_EQ(StringUtil::textWithCount("Groups", 0), "Groups");
}
