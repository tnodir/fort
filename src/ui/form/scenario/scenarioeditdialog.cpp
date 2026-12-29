#include "scenarioeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/selector/groupsselector.h>
#include <form/dialog/dialogsizekeeper.h>
#include <form/opt/pages/addressespage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/proxylistmodel.h>
#include <user/iniuser.h>
#include <util/iconutil.h>

#include "scenarioscontroller.h"

using namespace Fort;

ScenarioEditDialog::ScenarioEditDialog(ScenariosController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
}

void ScenarioEditDialog::initialize(const Scenario &scenario)
{
    m_scenario = scenario;

    retranslateUi();

    m_editName->setStartText(m_scenario.name);
    m_editName->setPlaceholderText(
            m_scenario.scenarioId == Scenario::DefaultId ? Scenario::defaultName() : QString());
    m_editNotes->setText(m_scenario.notes);

    initializeFlags();

    ControlUtil::selectComboBoxData(m_comboProxy, int(m_scenario.defaultProxy.proxyId));
    m_cbProxyAllPrograms->setChecked(m_scenario.defaultProxy.allPrograms);

    m_btGroups->setMask(m_scenario.groupsOnMask);
    updateGroupsWarning();

    m_editName->setFocus();
}

void ScenarioEditDialog::initializeFlags()
{
    const FirewallConf conf(m_scenario.flags);

    m_comboBlockTraffic->setCurrentIndex(conf.blockTrafficIndex());
    m_comboFilterMode->setCurrentIndex(conf.filterMode());
    m_cbFilterLocals->setChecked(conf.filterLocals());
    m_cbFilterLocalNet->setChecked(conf.filterLocalNet());
    m_cbSpeedLimiterEnabled->setChecked(conf.speedLimiterEnabled());
    m_cbProxyEnabled->setChecked(conf.proxyEnabled());
}

void ScenarioEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Name:"));
    m_labelNotes->setText(tr("Notes:"));

    m_labelBlockTraffic->setText(tr("Block Traffic:"));
    ControlUtil::setComboBoxTexts(m_comboBlockTraffic, FirewallConf::blockTrafficNames());
    ControlUtil::setComboBoxIcons(m_comboBlockTraffic, FirewallConf::blockTrafficIconPaths());

    m_labelFilterMode->setText(tr("Filter Mode:"));
    ControlUtil::setComboBoxTexts(m_comboFilterMode, FirewallConf::filterModeNames());
    ControlUtil::setComboBoxIcons(m_comboFilterMode, FirewallConf::filterModeIconPaths());

    m_cbFilterLocals->setText(tr("Filter Local Addresses"));
    m_cbFilterLocals->setToolTip(AddressesPage::filterLocalsToolTip());
    m_cbFilterLocalNet->setText(tr("Filter Local Network"));
    m_cbSpeedLimiterEnabled->setText(tr("Speed Limiter Enabled"));

    const QString proxyToolTip =
            Proxy::isSupported() ? QString() : ProxyListModel::unsupportedText();

    m_cbProxyEnabled->setText(tr("Proxy Enabled"));
    m_cbProxyEnabled->setToolTip(proxyToolTip);
    m_labelProxy->setText(tr("Default Proxy:"));
    m_comboProxy->setItemText(0, ProxyListModel::defaultProxyName(0));
    m_comboProxy->setToolTip(proxyToolTip);
    m_cbProxyAllPrograms->setText(ProxyListModel::allProgramsText());
    m_cbProxyAllPrograms->setToolTip(ProxyListModel::allProgramsToolTip());

    m_labelGroups->setText(tr("Groups:"));
    m_btGroups->retranslateUi();
    m_labelGroupsWarning->setText(
            tr("The disabled Groups don't block their programs now: "
               "\"Block traffic for disabled Groups\" is off in the Options."));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Scenario"));
}

void ScenarioEditDialog::setupController()
{
    connect(ctrl(), &ScenariosController::retranslateUi, this, &ScenarioEditDialog::retranslateUi);

    // Skip the hosts' status updates
    proxyListModel()->connectColumnChanged(
            int(ProxyListColumn::Name), this, [this] { updateProxyCombo(); });
    connect(confProxyManager(), &ConfProxyManager::proxyRemoved, this,
            &ScenarioEditDialog::onProxyRemoved);

    connect(confGroupManager(), &ConfGroupManager::groupAdded, this,
            &ScenarioEditDialog::updateGroups);
    connect(confGroupManager(), &ConfGroupManager::groupRemoved, this,
            &ScenarioEditDialog::updateGroups);

    connect(confManager(), &ConfManager::confChanged, this,
            &ScenarioEditDialog::updateGroupsWarning);
}

void ScenarioEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/luggage_brown.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "scenarios");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(500);
    new DialogSizeKeeper(this, IniUser::scenarioEditDialogGroup());
}

QLayout *ScenarioEditDialog::setupMainLayout()
{
    // Name
    auto nameLayout = setupNameLayout();

    // Traffic
    auto trafficLayout = setupTrafficLayout();

    // Proxy
    auto proxyLayout = setupProxyLayout();

    // Groups
    auto groupsLayout = setupGroupsLayout();

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(nameLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(trafficLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(proxyLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(groupsLayout);
    layout->addStretch();
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *ScenarioEditDialog::setupNameLayout()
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

    return layout;
}

QLayout *ScenarioEditDialog::setupTrafficLayout()
{
    auto layout = new QFormLayout();

    // Block Traffic
    m_comboBlockTraffic = ControlUtil::createComboBox();
    m_comboBlockTraffic->setObjectName("comboBlockTraffic");
    m_comboBlockTraffic->setFixedWidth(200);

    layout->addRow("Block Traffic:", m_comboBlockTraffic);
    m_labelBlockTraffic = ControlUtil::formRowLabel(layout, m_comboBlockTraffic);

    // Filter Mode
    m_comboFilterMode = ControlUtil::createComboBox();
    m_comboFilterMode->setObjectName("comboFilterMode");
    m_comboFilterMode->setFixedWidth(200);

    layout->addRow("Filter Mode:", m_comboFilterMode);
    m_labelFilterMode = ControlUtil::formRowLabel(layout, m_comboFilterMode);

    layout->addRow(ControlUtil::createHSeparator());

    // Filter Local Addresses
    m_cbFilterLocals = new QCheckBox();
    m_cbFilterLocals->setObjectName("cbFilterLocals");

    // Filter Local Network
    m_cbFilterLocalNet = new QCheckBox();
    m_cbFilterLocalNet->setObjectName("cbFilterLocalNet");

    layout->addRow(ControlUtil::createHLayoutByWidgets(
            { m_cbFilterLocals, m_cbFilterLocalNet, /*stretch*/ nullptr }));

    // Speed Limiter Enabled
    m_cbSpeedLimiterEnabled = new QCheckBox();
    m_cbSpeedLimiterEnabled->setObjectName("cbSpeedLimiterEnabled");
    layout->addRow(m_cbSpeedLimiterEnabled);

    return layout;
}

QLayout *ScenarioEditDialog::setupProxyLayout()
{
    auto layout = new QFormLayout();

    // Proxy Enabled
    m_cbProxyEnabled = new QCheckBox();
    m_cbProxyEnabled->setObjectName("cbProxyEnabled");
    m_cbProxyEnabled->setEnabled(Proxy::isSupported());

    // Default Proxy for All Programs
    m_cbProxyAllPrograms = new QCheckBox();
    m_cbProxyAllPrograms->setObjectName("cbProxyAllPrograms");
    m_cbProxyAllPrograms->setEnabled(Proxy::isSupported());

    layout->addRow(ControlUtil::createHLayoutByWidgets(
            { m_cbProxyEnabled, m_cbProxyAllPrograms, /*stretch*/ nullptr }));

    // Default Proxy
    m_comboProxy = ControlUtil::createComboBox();
    m_comboProxy->setObjectName("comboProxy");
    m_comboProxy->setFixedWidth(180);
    m_comboProxy->setEnabled(Proxy::isSupported());

    updateProxyCombo();

    layout->addRow("Default Proxy:", m_comboProxy);
    m_labelProxy = ControlUtil::formRowLabel(layout, m_comboProxy);

    return layout;
}

QLayout *ScenarioEditDialog::setupGroupsLayout()
{
    auto layout = new QFormLayout();

    // Groups
    m_btGroups = new GroupsSelector();
    m_btGroups->setObjectName("btGroups");

    auto groupsLayout =
            ControlUtil::createHLayoutByWidgets({ m_btGroups, /*stretch*/ nullptr }, /*margin=*/0);

    layout->addRow("Groups:", groupsLayout);
    m_labelGroups = ControlUtil::formRowLabel(layout, groupsLayout);

    // Groups don't block
    m_labelGroupsWarning = ControlUtil::createLabel();
    m_labelGroupsWarning->setObjectName("labelGroupsWarning");

    m_groupsWarning = ControlUtil::createWarning(m_labelGroupsWarning);
    layout->addRow(m_groupsWarning);

    return layout;
}

QLayout *ScenarioEditDialog::setupButtons()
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
    layout->addStretch();
    layout->addWidget(m_btOk);
    layout->addWidget(m_btCancel);

    return layout;
}

void ScenarioEditDialog::updateProxyCombo()
{
    ControlUtil::refillComboBoxes({ m_comboProxy }, [&] {
        m_comboProxy->addItem(ProxyListModel::defaultProxyName(0), 0);

        proxyListModel()->addProxyItems(
                [&](const QString &name, int proxyId) { m_comboProxy->addItem(name, proxyId); });
    });
}

// Cleared from the Scenarios already
void ScenarioEditDialog::onProxyRemoved(quint8 proxyId)
{
    auto &defaultProxy = m_scenario.defaultProxy;

    if (defaultProxy.proxyId == proxyId) {
        defaultProxy.proxyId = 0;
    }
}

void ScenarioEditDialog::updateGroups()
{
    Scenario saved = confScenarioManager()->newScenario();
    if (!isEmpty() && !confScenarioManager()->loadScenarioById(saved, m_scenario.scenarioId))
        return;

    const quint32 changedMask = m_scenario.groupsOnMask ^ saved.groupsOnMask;

    m_btGroups->setMask((m_btGroups->mask() & ~changedMask) | (saved.groupsOnMask & changedMask));

    m_scenario.groupsOnMask = saved.groupsOnMask;
}

void ScenarioEditDialog::updateGroupsWarning()
{
    m_groupsWarning->setVisible(!conf().groupBlocked());
}

void ScenarioEditDialog::confirmSave()
{
    Scenario scenario = m_scenario;
    fillScenario(scenario);

    // Only the default Scenario may have no own name
    if (scenario.displayName().isEmpty()) {
        m_editName->setFocus();
        return;
    }

    const QString warning = ScenariosController::learntAppsDeletedWarning(scenario, m_scenario);
    if (warning.isEmpty()) {
        saveAndClose();
        return;
    }

    windowManager()->showConfirmBox(
            this, [this] { saveAndClose(); }, warning + "\n\n" + tr("Save the changes?"));
}

void ScenarioEditDialog::saveAndClose()
{
    if (save()) {
        this->close();
    }
}

bool ScenarioEditDialog::save()
{
    Scenario scenario = m_scenario;
    fillScenario(scenario);

    // Add new scenario
    if (isEmpty()) {
        return ctrl()->addScenario(scenario);
    }

    // Edit selected scenario
    if (scenario.isEqual(m_scenario))
        return true;

    return ctrl()->updateScenario(scenario, m_scenario);
}

void ScenarioEditDialog::fillScenario(Scenario &scenario) const
{
    scenario.defaultProxy = {
        .allPrograms = m_cbProxyAllPrograms->isChecked(),
        .proxyId = quint8(m_comboProxy->currentData().toUInt()),
    };
    scenario.groupsOnMask = m_btGroups->mask();
    scenario.name = m_editName->text();
    scenario.notes = m_editNotes->toPlainText();

    FirewallConf conf(scenario.flags);
    fillFlags(conf);

    scenario.flags = conf.scenarioFlags();
}

void ScenarioEditDialog::fillFlags(FirewallConf &conf) const
{
    conf.setBlockTrafficIndex(m_comboBlockTraffic->currentIndex());
    conf.setFilterMode(FirewallConf::FilterMode(m_comboFilterMode->currentIndex()));
    conf.setFilterLocals(m_cbFilterLocals->isChecked());
    conf.setFilterLocalNet(m_cbFilterLocalNet->isChecked());
    conf.setSpeedLimiterEnabled(m_cbSpeedLimiterEnabled->isChecked());
    conf.setProxyEnabled(m_cbProxyEnabled->isChecked());
}
