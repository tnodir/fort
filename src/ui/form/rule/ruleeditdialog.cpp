#include "ruleeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confrulemanager.h>
#include <conf/presetrulesmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/selector/terminatingruleselector.h>
#include <form/controls/selector/timeperiodselector.h>
#include <form/controls/selector/zonesselector.h>
#include <form/dialog/dialogsizekeeper.h>
#include <form/dialog/dialogutil.h>
#include <form/usage/usagesview.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/rulesetmodel.h>
#include <user/iniuser.h>
#include <util/conf/confbuffer.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/net/actionrange.h>
#include <util/stringutil.h>
#include <util/textareautil.h>

#include "filtereditdialog.h"
#include "rulescontroller.h"
#include "rulesetarea.h"

using namespace Fort;

namespace {

const QSize appIconSize(32, 32);

}

RuleEditDialog::RuleEditDialog(RulesController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
}

RuleSetModel *RuleEditDialog::ruleSetModel() const
{
    return m_ruleSetArea->ruleSetModel();
}

void RuleEditDialog::initialize(const RuleRow &ruleRow)
{
    m_ruleRow = ruleRow;

    initializeRuleSet(ruleRow.ruleId);

    retranslateUi();

    m_editName->setStartText(ruleRow.ruleName);
    m_editName->setClearButtonEnabled(true);

    const auto ruleIconPath = RuleListModel::ruleTypeIconPaths().value(ruleRow.ruleType);
    m_labelEditNotes->setPixmap(IconCache::pixmap(ruleIconPath, appIconSize));
    m_editNotes->setText(ruleRow.notes);

    m_labelRuleType->setText(tr("Type:"));
    m_comboRuleType->setCurrentIndex(ruleRow.ruleType);
    m_comboRuleType->setEnabled(isEmpty());

    m_cbEnabled->setChecked(ruleRow.enabled);
    m_cbTrayMenu->setChecked(ruleRow.trayMenu);

    m_rbAllow->setChecked(!ruleRow.blocked);
    m_rbBlock->setChecked(ruleRow.blocked && !ruleRow.ask);
    m_rbAsk->setChecked(ruleRow.ask);

    m_editRuleText->setText(ruleRow.ruleText);

    m_cbExclusive->setChecked(ruleRow.exclusive);

    m_btZones->setMask(ruleRow.zones.accept_mask);
    m_btZones->setUncheckedMask(ruleRow.zones.reject_mask);
    updateZonesLayout();

    m_cbInlineZones->setChecked(ruleRow.inlineZones);

    m_terminatingRuleSelector->initialize(ruleRow);

    m_periodSelector->setPeriodEnabled(ruleRow.periodEnabled);
    m_periodSelector->setPeriodId(ruleRow.periodId);

    m_cbLogAllowedConn->setChecked(ruleRow.logAllowedConn);
    m_cbLogBlockedConn->setChecked(ruleRow.logBlockedConn);

    initializeUsages();

    m_tabWidget->setCurrentIndex(0);

    initializeFocus();
}

void RuleEditDialog::initializeDuplicate(const RuleRow &ruleRow)
{
    RuleRow newRuleRow = ruleRow;
    newRuleRow.ruleId = 0; // a new rule
    newRuleRow.defaultPreset = false;
    newRuleRow.ruleName += " (Copy)";

    initialize(newRuleRow);

    initializeRuleSet(ruleRow.ruleId);
    ruleSetModel()->setEdited(true); // saved with the new rule
}

// The rule set of the rule by its id
void RuleEditDialog::initializeRuleSet(quint16 ruleId)
{
    Rule rule;
    rule.ruleId = ruleId;

    QStringList ruleSetNames;
    confRuleManager()->loadRuleSet(rule, &ruleSetNames);

    m_ruleRow.ruleSet = rule.ruleSet;

    m_ruleSetArea->initialize(m_ruleRow, ruleSetNames);
}

void RuleEditDialog::initializeUsages()
{
    const bool hasUsages =
            !isEmpty() && (Rule::ruleTypeBit(m_ruleRow.ruleType) & Rule::assignedRuleTypes()) != 0;

    m_usagesView->clearUsages();
    m_tabWidget->setTabEnabled(3, hasUsages);
}

void RuleEditDialog::initializeFocus()
{
    if (isEmpty()) {
        m_editName->setFocus();
    } else {
        m_editRuleText->setFocus();
    }
}

void RuleEditDialog::setupController()
{
    connect(ctrl(), &RulesController::retranslateUi, this, &RuleEditDialog::retranslateUi);
}

void RuleEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_tabWidget->setTabText(0, tr("General"));
    retranslatePresetsTabText();
    m_tabWidget->setTabText(2, tr("More"));
    m_tabWidget->setTabText(3, tr("Usages"));

    m_labelEditName->setText(tr("Name:"));
    m_editNotes->setPlaceholderText(tr("Notes"));

    retranslateComboRuleType();

    m_cbEnabled->setText(tr("Enabled"));
    m_cbTrayMenu->setText(tr("Tray Menu"));
    m_cbTrayMenu->setToolTip(tr("Show the Rule in the tray menu to switch it on and off"));

    m_rbAllow->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW));
    m_rbBlock->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_BLOCK));
    m_rbAsk->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK));
    m_rbAsk->setToolTip(tr("Ask to Connect: pause the connection till the user's decision"));

    m_cbExclusive->setText(tr("Exclusive"));
    m_cbExclusive->setToolTip(tr("Allow Rule: its Preset Rules are checked only when its "
                                 "own zones and text match"));
    m_btZones->retranslateUi();
    m_cbInlineZones->setText(tr("Inline Zones"));
    m_cbInlineZones->setToolTip(tr("Test the zones only by the \"zones\" filter of the "
                                   "Rule's text,\n"
                                   "not as the Rule's own condition"));
    m_btAddFilter->setToolTip(tr("Add Filter"));

    retranslateRulePlaceholderText();

    m_terminatingRuleSelector->retranslateUi();

    m_periodSelector->retranslateUi();
    m_periodSelector->setToolTip(tr("The Rule is active only in this Time Period."));

    m_ruleSetArea->retranslateUi();

    m_cbLogAllowedConn->setText(tr("Collect allowed connections"));
    m_cbLogBlockedConn->setText(tr("Collect blocked connections"));

    m_usagesView->retranslateUi();

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Rule"));
}

void RuleEditDialog::retranslatePresetsTabText()
{
    const int presetsCount = ruleSetModel()->rowCount();

    m_tabWidget->setTabText(1, StringUtil::textWithCount(tr("Presets"), presetsCount));
}

void RuleEditDialog::retranslateComboRuleType()
{
    ControlUtil::setComboBoxTexts(m_comboRuleType, RuleListModel::ruleTypeNames());
    ControlUtil::setComboBoxIcons(m_comboRuleType, RuleListModel::ruleTypeIconPaths());
}

void RuleEditDialog::retranslateRulePlaceholderText()
{
    const auto placeholderText = tr("# Examples:")
            // IP-Address:Port
            + '\n' + tr("# IP address and port:")
            + "\n1.1.1.1:udp(53)"
              "\n(1.1.1.1-8.8.8.8):(53,80-8080)"
              "\n1.1.1.1:80:dir(in)";

    m_editRuleText->setPlaceholderText(placeholderText);
}

void RuleEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/script.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "edit-rule-dialog");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(400);
    new DialogSizeKeeper(this, IniUser::ruleEditDialogGroup());
}

QLayout *RuleEditDialog::setupMainLayout()
{
    // Tab Bar
    setupTabBar();

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_tabWidget);
    layout->addLayout(buttonsLayout);

    return layout;
}

void RuleEditDialog::setupTabBar()
{
    auto generalTab = setupGeneralTab();
    auto presetsTab = setupPresetsTab();
    auto moreTab = setupMoreTab();
    auto usagesTab = setupUsagesTab();

    m_tabWidget = new QTabWidget();
    m_tabWidget->setObjectName("tabWidget");
    m_tabWidget->addTab(generalTab, QString());
    m_tabWidget->addTab(presetsTab, QString());
    m_tabWidget->addTab(moreTab, QString());
    m_tabWidget->addTab(usagesTab, QString());

    connect(ruleSetModel(), &RuleSetModel::rowCountChanged, this,
            &RuleEditDialog::retranslatePresetsTabText);
}

QWidget *RuleEditDialog::setupGeneralTab()
{
    // Form Layout
    auto formLayout = setupFormLayout();

    // Allow/Block Actions Layout
    auto actionsLayout = setupActionsLayout();

    // Zones Layout
    auto zonesLayout = setupZonesLayout();

    // Rule Text
    m_editRuleText = new PlainTextEdit();
    m_editRuleText->setObjectName("editRuleText");

    // Terminating Rule
    m_terminatingRuleSelector = new TerminatingRuleSelector();
    m_terminatingRuleSelector->setObjectName("terminatingRuleSelector");

    // Time Period
    m_periodSelector = new TimePeriodSelector();
    m_periodSelector->setObjectName("periodSelector");

    auto layout = new QVBoxLayout();
    layout->addLayout(formLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(actionsLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(zonesLayout);
    layout->addWidget(m_editRuleText, 1);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_terminatingRuleSelector);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_periodSelector, 0, Qt::AlignLeft);

    return ControlUtil::wrapToWidget(layout);
}

QWidget *RuleEditDialog::setupPresetsTab()
{
    // Rule Set
    m_ruleSetArea = new RuleSetArea(Rule::ruleTypeBit(Rule::PresetRule));
    m_ruleSetArea->setObjectName("ruleSetArea");

    auto layout = new QVBoxLayout();
    layout->addWidget(m_ruleSetArea);

    return ControlUtil::wrapToWidget(layout);
}

QWidget *RuleEditDialog::setupMoreTab()
{
    // Log Layout
    auto logLayout = setupLogLayout();

    auto layout = new QVBoxLayout();
    layout->addLayout(logLayout);
    layout->addStretch();

    return ControlUtil::wrapToWidget(layout);
}

QWidget *RuleEditDialog::setupUsagesTab()
{
    // Usages
    m_usagesView = new UsagesView();
    m_usagesView->setObjectName("usagesView");

    connect(m_usagesView, &UsagesView::usagesRequested, this,
            [&] { m_usagesView->setUsages(confRuleManager()->ruleUsages(m_ruleRow.ruleId)); });

    auto layout = new QVBoxLayout();
    layout->addWidget(m_usagesView);

    return ControlUtil::wrapToWidget(layout);
}

QLayout *RuleEditDialog::setupFormLayout()
{
    auto layout = new QFormLayout();
    layout->setHorizontalSpacing(10);

    // Name
    m_editName = new LineEdit();
    m_editName->setObjectName("editName");
    m_editName->setMaxLength(1024);

    layout->addRow("Name:", m_editName);
    m_labelEditName = ControlUtil::formRowLabel(layout, m_editName);

    // Notes
    m_editNotes = new PlainTextEdit();
    m_editNotes->setObjectName("editNotes");
    m_editNotes->setFixedHeight(40);

    layout->addRow("Notes:", m_editNotes);
    m_labelEditNotes = ControlUtil::formRowLabel(layout, m_editNotes);
    m_labelEditNotes->setScaledContents(true);
    m_labelEditNotes->setFixedSize(appIconSize);

    // Rule Type
    m_comboRuleType = ControlUtil::createComboBox();
    m_comboRuleType->setObjectName("comboRuleType");
    m_comboRuleType->setMinimumWidth(100);

    layout->addRow("Type:", m_comboRuleType);
    m_labelRuleType = ControlUtil::formRowLabel(layout, m_comboRuleType);

    // Enabled; Tray Menu
    auto enabledLayout = setupEnabledLayout();

    layout->addRow(QString(), enabledLayout);

    return layout;
}

QLayout *RuleEditDialog::setupEnabledLayout()
{
    m_cbEnabled = new QCheckBox();
    m_cbEnabled->setObjectName("cbEnabled");
    m_cbTrayMenu = new QCheckBox();
    m_cbTrayMenu->setObjectName("cbTrayMenu");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_cbEnabled, ControlUtil::createVSeparator(), m_cbTrayMenu, /*stretch*/ nullptr });
    layout->setSpacing(10);

    return layout;
}

QLayout *RuleEditDialog::setupActionsLayout()
{
    // Allow
    m_rbAllow = new QRadioButton();
    m_rbAllow->setObjectName("rbAllow");
    m_rbAllow->setIcon(
            IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW)));
    m_rbAllow->setChecked(true);

    connect(m_rbAllow, &QRadioButton::toggled, this, &RuleEditDialog::updateZonesLayout);

    // Block
    m_rbBlock = new QRadioButton();
    m_rbBlock->setObjectName("rbBlock");
    m_rbBlock->setIcon(
            IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK)));

    // Ask
    m_rbAsk = new QRadioButton();
    m_rbAsk->setObjectName("rbAsk");
    m_rbAsk->setIcon(IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK)));

    auto layout = ControlUtil::createHLayoutByWidgets(
            { /*stretch*/ nullptr, m_rbAllow, m_rbBlock, m_rbAsk, /*stretch*/ nullptr });
    layout->setSpacing(12);

    return layout;
}

QLayout *RuleEditDialog::setupZonesLayout()
{
    // Exclusive
    m_cbExclusive = new QCheckBox();
    m_cbExclusive->setObjectName("cbExclusive");

    // Zones
    m_btZones = new ZonesSelector();
    m_btZones->setObjectName("btZones");
    m_btZones->setIsTristate(true);

    // Inline Zones
    m_cbInlineZones = new QCheckBox();
    m_cbInlineZones->setObjectName("cbInlineZones");

    // Add Filter
    m_btAddFilter = ControlUtil::createIconToolButton(
            ":/icons/filter_add.png", [&] { openFilterEditForm(); });
    m_btAddFilter->setObjectName("btAddFilter");

    auto layout =
            ControlUtil::createHLayoutByWidgets({ m_cbExclusive, ControlUtil::createVSeparator(),
                    m_btZones, m_cbInlineZones, /*stretch*/ nullptr, m_btAddFilter });

    return layout;
}

QLayout *RuleEditDialog::setupLogLayout()
{
    m_cbLogAllowedConn = new QCheckBox();
    m_cbLogAllowedConn->setObjectName("cbLogAllowedConn");
    m_cbLogBlockedConn = new QCheckBox();
    m_cbLogBlockedConn->setObjectName("cbLogBlockedConn");

    auto layout = ControlUtil::createVLayoutByWidgets({ m_cbLogAllowedConn, m_cbLogBlockedConn });

    return layout;
}

QLayout *RuleEditDialog::setupButtons()
{
    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] { confirmSave(); });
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

void RuleEditDialog::updateZonesLayout()
{
    const bool enabled = m_rbAllow->isChecked();

    m_cbExclusive->setEnabled(enabled);
}

void RuleEditDialog::confirmSave()
{
    if (!validateFields())
        return;

    Rule rule;
    fillRule(rule);

    if (!isDefaultPresetEdited(rule)) {
        saveAndClose(rule);
        return;
    }

    windowManager()->showConfirmBox(
            this, [this, rule]() mutable { saveAndClose(rule); },
            tr("The default Preset Rule is updated by the program's new versions: your changes"
               " will be lost, except the Enabled and Tray Menu flags. Duplicate it to keep them."
               "\n\nSave the changes?"));
}

void RuleEditDialog::saveAndClose(Rule &rule)
{
    if (save(rule)) {
        this->close();
    }
}

bool RuleEditDialog::save(Rule &rule)
{
    // Add new rule
    if (isEmpty()) {
        return ctrl()->addOrUpdateRule(rule);
    }

    // Edit selected rule
    return saveRule(rule);
}

bool RuleEditDialog::saveRule(Rule &rule)
{
    if (rule.ruleSetEdited || !rule.isOptionsEqual(m_ruleRow)) {
        rule.ruleId = m_ruleRow.ruleId;

        return ctrl()->addOrUpdateRule(rule);
    }

    if (!rule.isNameEqual(m_ruleRow)) {
        return ctrl()->updateRuleName(m_ruleRow.ruleId, rule.ruleName);
    }

    return true;
}

// The changes lost on the default Preset Rules' update
bool RuleEditDialog::isDefaultPresetEdited(const Rule &rule) const
{
    if (!m_ruleRow.defaultPreset)
        return false;

    Rule presetRule = rule;
    PresetRulesManager::keepUserFlags(presetRule, m_ruleRow);

    return !presetRule.isContentEqual(m_ruleRow);
}

bool RuleEditDialog::validateFields() const
{
    // Name
    if (!validateEditName())
        return false;

    // Global Rules Count
    if (!validateComboRuleType())
        return false;

    // Rule Text
    if (!validateEditRuleText())
        return false;

    return true;
}

bool RuleEditDialog::validateEditName() const
{
    if (m_editName->text().isEmpty()) {
        focusGeneralField(m_editName);
        return false;
    }

    return true;
}

bool RuleEditDialog::validateComboRuleType() const
{
    const auto ruleType = Rule::RuleType(m_comboRuleType->currentIndex());
    if (confRuleManager()->isGlobalRulesCountExceeded(ruleType)) {
        windowManager()->showErrorBox(tr("Global rules count exceeded!"));
        focusGeneralField(m_comboRuleType);
        return false;
    }

    return true;
}

bool RuleEditDialog::validateEditRuleText() const
{
    const auto ruleText = m_editRuleText->toPlainText();
    if (!ruleText.isEmpty()) {
        ConfBuffer confBuf;
        if (!confBuf.validateRuleText(ruleText)) {
            windowManager()->showErrorBox(confBuf.errorMessage());
            focusGeneralField(m_editRuleText);
            return false;
        }
    }

    return true;
}

void RuleEditDialog::focusGeneralField(QWidget *widget) const
{
    m_tabWidget->setCurrentIndex(0);
    widget->setFocus();
}

void RuleEditDialog::fillRule(Rule &rule) const
{
    rule.ruleType = Rule::RuleType(m_comboRuleType->currentIndex());

    rule.enabled = m_cbEnabled->isChecked();
    rule.trayMenu = m_cbTrayMenu->isChecked();
    rule.blocked = !m_rbAllow->isChecked();
    rule.ask = m_rbAsk->isChecked();
    rule.exclusive = m_cbExclusive->isChecked();

    m_terminatingRuleSelector->fillRule(rule);

    rule.logAllowedConn = m_cbLogAllowedConn->isChecked();
    rule.logBlockedConn = m_cbLogBlockedConn->isChecked();

    rule.zones.accept_mask = m_btZones->mask();
    rule.zones.reject_mask = m_btZones->uncheckedMask();

    rule.inlineZones = m_cbInlineZones->isChecked();

    rule.periodEnabled = m_periodSelector->periodEnabled();
    rule.periodId = m_periodSelector->periodId();

    rule.ruleName = m_editName->text();
    rule.notes = m_editNotes->toPlainText();
    rule.ruleText = m_editRuleText->toPlainText();

    rule.ruleSetEdited = ruleSetModel()->edited();
    rule.ruleSet = ruleSetModel()->ruleSet();
}

void RuleEditDialog::openFilterEditForm()
{
    auto w = new FilterEditDialog(/*isRuleFilter=*/true, this);
    ControlUtil::deleteOnClose(w);

    connect(w, &FilterEditDialog::filterSaved, this, [&](const QString &filterText) {
        TextAreaUtil::appendText(m_editRuleText, filterText);
    });

    w->initialize();

    DialogUtil::showDialog(w);
}
