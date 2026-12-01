#pragma once

#include <googletest.h>

#include <sqlite/dbquery.h>

#include <conf/confmanager.h>
#include <conf/confrulemanager.h>
#include <util/conf/confutil.h>
#include <util/ioc/ioccontainer.h>

class ConfRuleManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void ConfRuleManagerTest::SetUp() { }

void ConfRuleManagerTest::TearDown() { }

TEST_F(ConfRuleManagerTest, checkRuleSetValid)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfRuleManager confRuleManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfRuleManager>(confRuleManager);

    confManager.setUp();

    const auto addRuleSet = [&](quint16 ruleId, quint16 subRuleId) {
        return DbQuery(confManager.sqliteDb())
                .sql("INSERT INTO rule_set(rule_id, sub_rule_id, order_index)"
                     "  VALUES(?1, ?2, 1);")
                .vars({ ruleId, subRuleId })
                .executeOk();
    };

    const int depthMax = ConfUtil::ruleSetDepthMaxCount();

    // The chain of Rules: 1 -> 2 -> ... -> depthMax + 1
    for (quint16 ruleId = 1; ruleId <= depthMax; ++ruleId) {
        ASSERT_TRUE(confRuleManager.checkRuleSetValid(ruleId, ruleId + 1, /*edgeDepth=*/1))
                << ruleId;
        ASSERT_TRUE(addRuleSet(ruleId, ruleId + 1));
    }

    // Its next Rule, below the deepest one
    ASSERT_FALSE(confRuleManager.checkRuleSetValid(depthMax + 1, depthMax + 2, /*edgeDepth=*/1));

    // Its parent Rule, above the top one
    ASSERT_FALSE(confRuleManager.checkRuleSetValid(100, 1, /*edgeDepth=*/1));

    // A Program's set: the chain's top Rule stays the top one
    ASSERT_TRUE(confRuleManager.checkRuleSetValid(0, 1, /*edgeDepth=*/0));

    // A loop: 200 -> 201 -> 200
    ASSERT_TRUE(addRuleSet(200, 201));
    ASSERT_FALSE(confRuleManager.checkRuleSetValid(201, 200, /*edgeDepth=*/1));
}
