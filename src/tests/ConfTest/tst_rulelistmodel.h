#pragma once

#include <googletest.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/sqlitedb.h>

#include <conf/confmanager.h>
#include <conf/confrulemanager.h>
#include <conf/conftimeperiodmanager.h>
#include <model/rulelistmodel.h>
#include <util/ioc/ioccontainer.h>

class RuleListModelTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    void addRules(const QStringList &names, Rule::RuleType ruleType);

    QStringList modelNames(Rule::RuleType ruleType) const;

protected:
    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfRuleManager m_confRuleManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    NiceMock<MockDriverManager> m_driverManager;
};

void RuleListModelTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfRuleManager>(m_confRuleManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<DriverManager>(m_driverManager);

    ON_CALL(m_driverManager, writeRules).WillByDefault(Return(true));

    m_confManager.setUp();
}

void RuleListModelTest::addRules(const QStringList &names, Rule::RuleType ruleType)
{
    for (const QString &name : names) {
        Rule rule;
        rule.ruleType = ruleType;
        rule.ruleName = name;

        ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule)) << name.toStdString();
    }
}

QStringList RuleListModelTest::modelNames(Rule::RuleType ruleType) const
{
    const RuleListModel model;
    const QModelIndex root = model.indexRoot(ruleType);

    QStringList names;
    const int count = model.rowCount(root);
    for (int row = 0; row < count; ++row) {
        names << model.ruleRowAt(model.index(row, 0, root)).ruleName;
    }
    return names;
}

// By the statistics of the Rules of one type SQLite reads the table, not the names' index
TEST_F(RuleListModelTest, sortedByName)
{
    addRules({ "delta", "Bravo", "echo", "alpha", "Charlie" }, Rule::AppRule);

    ASSERT_TRUE(m_confManager.sqliteDb()->execute("ANALYZE;"));

    ASSERT_EQ(modelNames(Rule::AppRule),
            QStringList({ "alpha", "Bravo", "Charlie", "delta", "echo" }));
}
