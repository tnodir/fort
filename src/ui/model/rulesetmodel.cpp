#include "rulesetmodel.h"

#include <QLoggingCategory>

#include <conf/confrulemanager.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>

#include "rulelistmodel.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("model.ruleSet");

}

RuleSetModel::RuleSetModel(QObject *parent) : StringListModel(parent)
{
    connect(confRuleManager(), &ConfRuleManager::ruleRemoved, this, &RuleSetModel::onRuleRemoved);
}

void RuleSetModel::setEdited(bool v)
{
    m_edited = v;

    if (m_edited) {
        emit rowCountChanged();
    }
}

void RuleSetModel::initialize(const Rule &rule, const QStringList &ruleSetNames)
{
    setEdited(false);

    m_ruleType = rule.ruleType;
    m_ruleId = rule.ruleId;
    m_ruleSet = rule.ruleSet;

    setList(ruleSetNames);
}

void RuleSetModel::addRule(const RuleRow &ruleRow)
{
    if (m_ruleSet.size() >= ConfUtil::ruleSetMaxCount()) {
        qCDebug(LC) << "Rule Set is full";
        return;
    }

    const quint16 subRuleId = ruleRow.ruleId;

    if (m_ruleSet.contains(subRuleId)) {
        qCDebug(LC) << "Sub-Rule already exists";
        return;
    }

    // A Program's set adds no edge: its Rules are the top ones
    int edgeDepth = (m_ruleType == Rule::RuleNone ? 0 : 1);
    if (m_ruleType == Rule::PresetRule) {
        ++edgeDepth; // reserved for its parent Rule
    }

    if (!confRuleManager()->checkRuleSetValid(m_ruleId, subRuleId, edgeDepth)) {
        qCDebug(LC) << "Rule Set is invalid: loop detected or depth exceeded";
        return;
    }

    m_ruleSet.append(subRuleId);

    insert(ruleRow.ruleName);

    setEdited(true);
}

void RuleSetModel::remove(int row)
{
    row = adjustRow(row);

    m_ruleSet.remove(row);

    StringListModel::remove(row);

    setEdited(true);
}

void RuleSetModel::move(int fromRow, int toRow)
{
    if (!StringListModel::canMove(fromRow, toRow))
        return;

    m_ruleSet.move(fromRow, toRow);

    StringListModel::move(fromRow, toRow);

    setEdited(true);
}

void RuleSetModel::onRuleRemoved(quint16 ruleId)
{
    const int row = m_ruleSet.indexOf(ruleId);
    if (row < 0)
        return;

    remove(row); // the deleted Rule's id can be reused
}
