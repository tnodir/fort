#include "groupeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <conf/confgroupmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/scenarioinfo.h>
#include <form/controls/selector/ruleselector.h>
#include <form/controls/selector/timeperiodselector.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/grouplistmodel.h>
#include <user/iniuser.h>
#include <util/iconutil.h>

#include "groupscontroller.h"

using namespace Fort;

GroupEditDialog::GroupEditDialog(GroupsController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
}

void GroupEditDialog::initialize(const Group &group)
{
    m_group = group;
    m_enabledEdited = false;

    retranslateUi();

    m_editName->setStartText(group.groupName);
    m_editNotes->setText(group.notes);
    m_cbEnabled->setChecked(group.enabled);
    m_cbExclusive->setChecked(group.exclusive);

    m_ruleSelector->setRuleId(group.ruleId);

    m_periodSelector->setPeriodEnabled(group.periodEnabled);
    m_periodSelector->setPeriodId(group.periodId);

    initializeFocus();
}

void GroupEditDialog::initializeFocus()
{
    m_editName->setFocus();
}

void GroupEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Name:"));
    m_labelNotes->setText(tr("Notes:"));

    m_cbEnabled->setText(tr("Enabled"));

    // A new Group's state is set in all the Scenarios
    m_scenarioInfo->setInfoText(isEmpty()
                    ? QString()
                    : tr("\"Enabled\" is changed in the active Scenario \"%1\" only."));

    m_cbExclusive->setText(tr("Exclusive"));
    m_cbExclusive->setToolTip(
            tr("A program is enabled only if ANY of its exclusive groups is enabled,\n"
               "or, without exclusive groups, ANY of its groups is enabled."));

    m_labelRule->setText(tr("Rule:"));
    m_ruleSelector->retranslateUi();
    m_ruleSelector->setToolTip(tr("The Rule is applied to the Group's programs before their own"
                                  " Rule,\n"
                                  "while the Group is active."));

    m_periodSelector->retranslateUi();
    m_periodSelector->setToolTip(tr("The Group is active only in this Time Period."));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Group"));
}

void GroupEditDialog::setupController()
{
    connect(ctrl(), &GroupsController::retranslateUi, this, &GroupEditDialog::retranslateUi);

    connect(confGroupManager(), &ConfGroupManager::groupUpdated, this,
            &GroupEditDialog::updateEnabled);
}

void GroupEditDialog::updateEnabled()
{
    if (isEmpty())
        return;

    Group group;
    if (!confGroupManager()->loadGroupById(group, m_group.groupId))
        return;

    m_group.enabled = group.enabled;

    if (!m_enabledEdited) {
        m_cbEnabled->setChecked(group.enabled);
    }
}

void GroupEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/application_double.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "groups");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(500);
    new DialogSizeKeeper(this, IniUser::groupEditDialogGroup());
}

QLayout *GroupEditDialog::setupMainLayout()
{
    // Name
    auto nameLayout = setupNameLayout();

    // Options
    auto optionsLayout = setupOptionsLayout();

    // Time Period
    m_periodSelector = new TimePeriodSelector();
    m_periodSelector->setObjectName("periodSelector");

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(nameLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(optionsLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_periodSelector, 0, Qt::AlignLeft);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *GroupEditDialog::setupNameLayout()
{
    auto layout = new QFormLayout();

    // Name
    m_editName = new LineEdit();
    m_editName->setObjectName("editName");
    m_editName->setMaxLength(256);

    layout->addRow("Name:", m_editName);
    m_labelName = ControlUtil::formRowLabel(layout, m_editName);

    // Notes
    m_editNotes = new PlainTextEdit();
    m_editNotes->setObjectName("editNotes");
    m_editNotes->setFixedHeight(40);

    layout->addRow("Notes:", m_editNotes);
    m_labelNotes = ControlUtil::formRowLabel(layout, m_editNotes);

    // Enabled
    m_cbEnabled = new QCheckBox();
    m_cbEnabled->setObjectName("cbEnabled");
    connect(m_cbEnabled, &QCheckBox::clicked, this, [&] { m_enabledEdited = true; });

    layout->addRow(QString(), m_cbEnabled);

    // Active Scenario
    m_scenarioInfo = new ScenarioInfo();

    layout->addRow(QString(), m_scenarioInfo);

    // Exclusive
    m_cbExclusive = new QCheckBox();
    m_cbExclusive->setObjectName("cbExclusive");

    layout->addRow(QString(), m_cbExclusive);

    return layout;
}

QLayout *GroupEditDialog::setupOptionsLayout()
{
    auto layout = new QFormLayout();
    layout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);

    // Rule
    m_ruleSelector = new RuleSelector();
    m_ruleSelector->setObjectName("ruleSelector");
    m_ruleSelector->setMinimumWidth(250);

    layout->addRow("Rule:", m_ruleSelector);
    m_labelRule = ControlUtil::formRowLabel(layout, m_ruleSelector);

    return layout;
}

QLayout *GroupEditDialog::setupButtons()
{
    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] {
        if (save()) {
            this->close();
        }
    });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Cancel
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");
    connect(m_btCancel, &QAbstractButton::clicked, this, &QWidget::close);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_btOk, 1, Qt::AlignRight);
    layout->addWidget(m_btCancel);

    return layout;
}

bool GroupEditDialog::save()
{
    if (m_editName->text().isEmpty()) {
        m_editName->setFocus();
        return false;
    }

    Group group;
    fillGroup(group);

    // Add new group
    if (isEmpty()) {
        return ctrl()->addOrUpdateGroup(group);
    }

    // Edit selected group
    return saveGroup(group);
}

bool GroupEditDialog::saveGroup(Group &group)
{
    if (!group.isOptionsEqual(m_group)) {
        group.groupId = m_group.groupId;

        return ctrl()->addOrUpdateGroup(group);
    }

    if (!group.isNameEqual(m_group)) {
        return ctrl()->updateGroupName(m_group.groupId, group.groupName);
    }

    return true;
}

void GroupEditDialog::fillGroup(Group &group) const
{
    group.groupName = m_editName->text();
    group.notes = m_editNotes->toPlainText();
    group.enabled = m_cbEnabled->isChecked();
    group.exclusive = m_cbExclusive->isChecked();
    group.ruleId = m_ruleSelector->ruleId();
    group.periodEnabled = m_periodSelector->periodEnabled();
    group.periodId = m_periodSelector->periodId();
}
