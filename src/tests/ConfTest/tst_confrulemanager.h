#pragma once

#include <googletest.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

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

TEST_F(ConfRuleManagerTest, updateDriverRulesOnError)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfRuleManager confRuleManager;
    NiceMock<MockDriverManager> driverManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfRuleManager>(confRuleManager);
    ioc.set<DriverManager>(driverManager);

    confManager.setUp();

    int writesCount = 0;
    ON_CALL(driverManager, writeRules).WillByDefault([&](QByteArray &, bool) {
        ++writesCount;
        return true;
    });

    Rule rule;
    rule.ruleName = "Rule";
    rule.ruleText = "1.1.1.1";
    ASSERT_TRUE(confRuleManager.addOrUpdateRule(rule));
    ASSERT_EQ(writesCount, 1);

    // A wrong text
    ASSERT_TRUE(confRuleManager.updateRuleText(rule.ruleId, "1.1.1.1.1"));
    ASSERT_EQ(writesCount, 1);

    ASSERT_TRUE(confRuleManager.updateRuleText(rule.ruleId, "2.2.2.2"));
    ASSERT_EQ(writesCount, 2);

    // The rule sets' reading error: an integer overflow
    ASSERT_TRUE(confManager.sqliteDb()->execute("DROP TABLE rule_set;"));
    ASSERT_TRUE(confManager.sqliteDb()->execute(
            "CREATE VIEW rule_set AS SELECT 1 AS rule_id, 2 AS sub_rule_id,"
            "  abs(-9223372036854775807 - 1) AS order_index;"));

    confRuleManager.updateDriverRules();
    ASSERT_EQ(writesCount, 2);

    // Not prepared
    ASSERT_TRUE(confManager.sqliteDb()->execute("DROP VIEW rule_set;"));

    confRuleManager.updateDriverRules();
    ASSERT_EQ(writesCount, 2);
}

TEST_F(ConfRuleManagerTest, rollbackOnRuleSetError)
{
    IocContainer ioc;
    ioc.pinToThread();

    ConfManager confManager(":memory:");
    ConfRuleManager confRuleManager;
    NiceMock<MockDriverManager> driverManager;

    ioc.set<ConfManager>(confManager);
    ioc.set<ConfRuleManager>(confRuleManager);
    ioc.set<DriverManager>(driverManager);

    confManager.setUp();

    ON_CALL(driverManager, writeRules).WillByDefault(Return(true));

    Rule rule;
    rule.ruleName = "Rule";
    rule.ruleSet = { 10 };
    rule.ruleSetEdited = true;
    ASSERT_TRUE(confRuleManager.addOrUpdateRule(rule));

    ASSERT_TRUE(confManager.sqliteDb()->executeStr(
            "CREATE TRIGGER rule_set_insert BEFORE INSERT ON rule_set WHEN NEW.sub_rule_id = 20"
            "  BEGIN SELECT RAISE(ABORT, 'test'); END;"));

    EXPECT_CALL(driverManager, writeRules).Times(0);

    rule.ruleName = "Edited";
    rule.ruleSet = { 10, 20 };
    ASSERT_FALSE(confRuleManager.addOrUpdateRule(rule));

    const auto selectValue = [&](const char *sql) {
        return DbQuery(confManager.sqliteDb()).sql(sql).vars({ rule.ruleId }).execute();
    };

    ASSERT_EQ(selectValue("SELECT name FROM rule WHERE rule_id = ?1;"), "Rule");
    ASSERT_EQ(selectValue("SELECT group_concat(sub_rule_id) FROM rule_set WHERE rule_id = ?1;"),
            "10");
}
