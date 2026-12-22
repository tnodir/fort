#pragma once

#include <googletest.h>

#include <model/conntextmatcher.h>
#include <util/ioc/ioccontainer.h>
#include <util/textmatcher.h>

#include <mocks/mockappinfocache.h>

class ConnTextMatcherTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    static bool isAppMatched(const QString &filter);

protected:
    IocContainer m_ioc;

    NiceMock<MockAppInfoCache> m_appInfoCache;
};

void ConnTextMatcherTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<AppInfoCache>(m_appInfoCache);
}

bool ConnTextMatcherTest::isAppMatched(const QString &filter)
{
    TextMatcher textMatcher;
    textMatcher.setFilter(filter);

    return ConnTextMatcher(textMatcher)
            .isProcMatched(R"(C:\Users\Test\AppData\Local\updater.exe)", /*pid=*/1234);
}

TEST_F(ConnTextMatcherTest, appPath)
{
    ASSERT_TRUE(isAppMatched("appdata"));
    ASSERT_TRUE(isAppMatched(R"(local\updater)"));
    ASSERT_TRUE(isAppMatched("appdata 1234"));
    ASSERT_FALSE(isAppMatched("appdata chrome"));

    // The file name and the path are apart
    ASSERT_TRUE(isAppMatched("/^updater"));
    ASSERT_TRUE(isAppMatched(R"(/^c:\\users\\.*\.exe$)"));
    ASSERT_FALSE(isAppMatched("/^appdata"));
}
