#include "optionspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <appinfo/appinfo.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <control/control_types.h>
#include <form/controls/controlutil.h>
#include <form/controls/labelspincombo.h>
#include <form/controls/scenarioinfo.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>
#include <fortmanager.h>
#include <fortsettings.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <model/proxylistmodel.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>

namespace {

const std::array timedOptionSecondsValues = { 10, 0, 20, 60, 60 * 2, 60 * 5, 60 * 10,
    60 * 60 /* 1 hour */, 60 * 60 * 24 /* 1 day */ };
inline constexpr int timedOptionSecondsMax = 99999; // ~27.7 hours

const std::array askToConnectSecondsValues = { 15, 10, 20, 30, 60, 60 * 2, 60 * 5 };
inline constexpr int askToConnectSecondsMax = 3600; // 1 hour

void updateComboBox(
        QComboBox *c, const QStringList &names, const QStringList &iconPaths, int currentIndex)
{
    int index = 0;
    for (const QString &name : names) {
        const QString &iconPath = iconPaths.at(index);

        c->setItemText(index, name);
        c->setItemData(index, name, Qt::ToolTipRole);
        c->setItemIcon(index, IconCache::icon(iconPath));

        ++index;
    }

    c->setCurrentIndex(currentIndex);
}

}

OptionsPage::OptionsPage(OptionsController *ctrl, QWidget *parent) : OptBasePage(ctrl, parent)
{
    setupUi();
}

void OptionsPage::onResetToDefault()
{
    m_cbFilterEnabled->setChecked(true);
    changeBlockTraffic(0);
    changeFilterMode(0);
    m_cbGroupBlocked->setChecked(true);
    m_cbSpeedLimiterEnabled->setChecked(true);
    m_cbProxyEnabled->setChecked(false);
    m_lscFilterOffSeconds->spinBox()->setValue(DEFAULT_FILTER_OFF_SECONDS);
    m_lscAutoLearnSeconds->spinBox()->setValue(ini().initialAutoLearnSeconds());
    m_lscAskToConnectSeconds->spinBox()->setValue(DEFAULT_ASK_TO_CONNECT_SECONDS);

    m_cbBootFilter->setChecked(false);
    m_cbStealthMode->setChecked(false);
    m_cbNoServiceControl->setChecked(false);
    ControlUtil::activateComboBox(m_comboCmdLineMode, Control::CmdLineFull);
    m_cbCheckPasswordOnUninstall->setChecked(false);
    m_cbPassword->setChecked(false);

    m_cbLogApp->setChecked(true);
    m_cbRemoveLearntApps->setChecked(false);
    m_cbPurgeOnMounted->setChecked(true);
    ControlUtil::activateComboBox(m_comboFileChangeAsk, IniOptions::FileChangeAskPublisher);

    ControlUtil::activateComboBox(m_comboVirusTotalMode, IniOptions::VirusTotalOff);
    m_editVirusTotalApiKey->clear();

    m_cbUpdateKeepCurrentVersion->setChecked(false);
    m_cbUpdateAutoDownload->setChecked(false);
    m_cbUpdateAutoInstall->setChecked(false);

    m_cbLogDebug->setChecked(false);
    m_cbLogConsole->setChecked(false);
    m_cbTraceEvents->setChecked(false);
}

void OptionsPage::onAboutToSave()
{
    savePassword();

    if (virusTotalApiKeyEdited()) {
        saveVirusTotalApiKey(ini(), m_editVirusTotalApiKey->text().trimmed());
    }
}

void OptionsPage::savePassword()
{
    auto settings = Fort::settings();
    auto &ini = this->ini();

    if (passwordEdited()) {
        const bool isPasswordCleared = (ini.hasPassword() && ini.password().isEmpty());
        if (isPasswordCleared && !settings->hasPassword()) {
            m_cbPassword->setChecked(false);
        }

        if (!ini.hasPassword()) {
            settings->resetCheckedPassword();
        }
    } else if (conf().iniEdited()) {
        ini.setHasPassword(settings->hasPassword());
    }
}

bool OptionsPage::saveVirusTotalApiKey(IniOptions &ini, const QString &apiKey)
{
    if (ini.setVirusTotalApiKey(apiKey))
        return true;

    Fort::windowManager()->showErrorBox(
            tr("Cannot encrypt the VirusTotal API key: it isn't changed"));

    return false;
}

void OptionsPage::onEditResetted()
{
    // Password
    setPasswordEdited(false);
    retranslateEditPassword();

    // VirusTotal
    setVirusTotalApiKeyEdited(false);
}

void OptionsPage::onRetranslateUi()
{
    m_gbTraffic->setTitle(tr("Traffic"));
    m_gbProtection->setTitle(tr("Self Protection"));
    m_gbProg->setTitle(tr("Programs"));
    m_gbVirusTotal->setTitle("VirusTotal");
    m_gbUpdate->setTitle(tr("Auto Update"));
    m_gbLogs->setTitle(tr("Logs"));

    m_cbFilterEnabled->setText(tr("Filter Enabled"));

    m_labelBlockTraffic->setText(tr("Block Traffic:"));
    retranslateComboBlockTraffic();

    m_labelFilterMode->setText(tr("Filter Mode:"));
    retranslateComboFilterMode();

    m_cbGroupBlocked->setText(tr("Block traffic for disabled Groups"));
    m_cbGroupBlocked->setToolTip(tr("Block the traffic of programs in a disabled Group"));
    m_cbSpeedLimiterEnabled->setText(tr("Speed Limiter Enabled"));
    m_cbProxyEnabled->setText(tr("Proxy Enabled"));
    m_cbProxyEnabled->setToolTip(Proxy::isSupported() ? tr("Redirect the programs' connections to "
                                                           "their proxies through the local relay")
                                                      : ProxyListModel::unsupportedText());

    m_lscFilterOffSeconds->label()->setText(tr("Filter Off duration:"));
    m_lscFilterOffSeconds->setToolTip(
            tr("How long the filter stays disabled, then it is enabled again (Disabled: no "
               "limit)"));
    m_lscAskToConnectSeconds->label()->setText(tr("Ask to Connect timeout:"));
    m_lscAskToConnectSeconds->setToolTip(
            tr("How long a connection waits for your decision, then it is blocked"));
    m_scenarioInfo->setInfoText(tr("Filter Mode, Block Traffic, Speed Limiter and Proxy Enabled"
                                   " are changed in the active Scenario \"%1\" only."));

    retranslateTimedOptions();

    m_cbBootFilter->setText(tr("Block traffic when Fort Firewall is not running"));
    m_cbBootFilter->setToolTip(
            tr("Keep the boot-time filter,\n"
               "so the traffic is blocked before the firewall starts and while it is stopped"));
    m_cbStealthMode->setText(tr("Stealth mode (Prevent port scanning)"));
    m_cbStealthMode->setToolTip(
            tr("Don't answer the incoming connection attempts to the closed ports"));
    m_cbNoServiceControl->setText(tr("Disable Service controls"));
    m_cbNoServiceControl->setToolTip(tr("Don't allow to stop or pause the Service"));
    m_labelCmdLineMode->setText(tr("Command Line:"));
    retranslateComboCmdLineMode();

    m_cbCheckPasswordOnUninstall->setText(tr("Check password on Uninstall"));
    m_cbPassword->setText(tr("Password:"));
    retranslateEditPassword();

    retranslatePasswordLock();

    retranslateProgBox();
    retranslateVirusTotalBox();

    m_cbUpdateKeepCurrentVersion->setText(tr("Keep current version"));
    m_cbUpdateKeepCurrentVersion->setToolTip(
            tr("Don't delete the last downloaded installer after installation"));
    m_cbUpdateAutoDownload->setText(tr("Auto-download new version"));
    m_cbUpdateAutoInstall->setText(tr("Auto-install after download"));

    m_cbLogDebug->setText(tr("Log debug messages"));
    m_cbLogConsole->setText(tr("Show log messages in console"));
    m_cbTraceEvents->setText(tr("Trace Driver Events"));
    m_cbTraceEvents->setToolTip(
            tr("Write the driver's configuration changes to the System event log"));
}

void OptionsPage::retranslateComboBlockTraffic()
{
    updateComboBox(m_comboBlockTraffic, FirewallConf::blockTrafficNames(),
            FirewallConf::blockTrafficIconPaths(), conf().blockTrafficIndex());
}

void OptionsPage::retranslateComboFilterMode()
{
    updateComboBox(m_comboFilterMode, FirewallConf::filterModeNames(),
            FirewallConf::filterModeIconPaths(), conf().filterMode());
}

void OptionsPage::retranslateComboCmdLineMode()
{
    // Sync with enum Control::CmdLineMode
    const QStringList list = { tr("Full"), tr("Confirmed"), tr("Read-only"), tr("Disabled") };

    ControlUtil::setComboBoxTexts(m_comboCmdLineMode, list, ini().cmdLineMode());

    m_comboCmdLineMode->setToolTip(
            tr("Confirmed: ask for the password on each control command which changes anything,"
               " allow the others as Read-only does. Requires the password to be set.\n"
               "Read-only: allow only the control commands which change nothing, without the"
               " password: all users of the computer can read the settings, the statistics and"
               " the connections.\n"
               "Disabled: reject the control commands.\n"
               "The Windows Explorer integration works only in the Full and Confirmed modes."));
}

void OptionsPage::retranslateTimedOptions()
{
    retranslateTimedOption(m_lscFilterOffSeconds);
    retranslateAutoLearnSeconds(m_lscAutoLearnSeconds);

    m_lscAskToConnectSeconds->setNames({ tr("Custom"), tr("10 seconds"), tr("20 seconds"),
            tr("30 seconds"), tr("1 minute"), tr("2 minutes"), tr("5 minutes") });
    m_lscAskToConnectSeconds->spinBox()->setSuffix(tr(" second(s)"));
}

void OptionsPage::retranslateAutoLearnSeconds(LabelSpinCombo *c)
{
    c->label()->setText(tr("Auto-learn duration:"));
    c->setToolTip(tr("How long the Auto-Learn Filter Mode lasts,\n"
                     "then it switches to \"Ask to Connect\" (Disabled: no limit)"));

    retranslateTimedOption(c);
}

void OptionsPage::retranslateTimedOption(LabelSpinCombo *c)
{
    c->setNames({ tr("Custom"), tr("Disabled"), tr("20 seconds"), tr("1 minute"), tr("2 minutes"),
            tr("5 minutes"), tr("10 minutes"), tr("1 hour"), tr("1 day") });
    c->spinBox()->setSuffix(tr(" second(s)"));
}

void OptionsPage::retranslateEditPassword()
{
    m_editPassword->setPlaceholderText(
            Fort::settings()->hasPassword() ? tr("Installed") : tr("Not Installed"));
}

void OptionsPage::retranslatePasswordLock()
{
    m_btPasswordLock->setText(tr("Lock the password (unlocked till \"%1\")")
                    .arg(Fort::settings()->passwordUnlockedTillText()));
}

void OptionsPage::retranslateProgBox()
{
    m_cbLogApp->setText(tr("Collect New Programs"));
    m_cbLogApp->setToolTip(tr("Add unknown programs which try to connect to the alerted ones"));
    m_cbRemoveLearntApps->setText(tr("Remove learnt programs on Auto-Learn Off"));
    m_cbRemoveLearntApps->setToolTip(
            tr("Delete the alerted programs, when the Auto-Learn Filter Mode is left"));
    m_cbPurgeOnMounted->setText(tr("Purge Obsolete only on mounted drives"));
    m_cbPurgeOnMounted->setToolTip(
            tr("Don't delete the programs of the drives which are not mounted now"));

    retranslateFileChangeAsk(m_labelFileChangeAsk, m_comboFileChangeAsk, ini().fileChangeAskMode());
}

void OptionsPage::retranslateFileChangeAsk(QLabel *label, QComboBox *c, int mode)
{
    label->setText(tr("Ask again on a file's change:"));
    label->setToolTip(tr("Ask again, when a Program's file differs from the saved one") + "\n\n"
            + AppInfo::overwrittenFileText());

    // Sync with enum IniOptions::FileChangeAskMode
    ControlUtil::setComboBoxTexts(
            c, { tr("Never"), tr("On the publisher's change"), tr("On any change") }, mode);
}

void OptionsPage::retranslateVirusTotalBox()
{
    retranslateVirusTotalMode(m_labelVirusTotalMode, m_comboVirusTotalMode, ini().virusTotalMode());
    retranslateVirusTotalApiKey(m_labelVirusTotalApiKey, m_editVirusTotalApiKey);

    m_labelVirusTotalLimits->setText(virusTotalLimitsText());
}

void OptionsPage::retranslateVirusTotalMode(QLabel *label, QComboBox *c, int mode)
{
    label->setText(tr("Check the files:"));

    // Sync with enum IniOptions::VirusTotalMode
    ControlUtil::setComboBoxTexts(
            c, { tr("Off"), tr("By the button"), tr("Automatically in the Alert") }, mode);

    c->setToolTip(tr("Ask VirusTotal how many antivirus engines detect a program's file.\n"
                     "Only the file's SHA-256 is sent, not the file. Requires the API key.\n"
                     "\n"
                     "By the button: in the Alert Program window and on editing a program.\n"
                     "Automatically in the Alert: also at once for the program shown there."));
}

void OptionsPage::retranslateVirusTotalApiKey(QLabel *label, QLineEdit *c)
{
    label->setText(tr("API key:"));
    c->setToolTip(tr("The API key of your VirusTotal account.\n"
                     "\n"
                     "It's saved encrypted for this computer: its other users can decrypt it,\n"
                     "and on another computer the key has to be entered again."));
}

QString OptionsPage::virusTotalLimitsText()
{
    return tr("VirusTotal's public API: up to 4 requests per minute"
              " and 500 per day, not for business use");
}

void OptionsPage::setupUi()
{
    // Column #1
    auto colLayout1 = setupColumn1();

    // Column #2
    auto colLayout2 = setupColumn2();

    // Main layout
    auto layout = new QHBoxLayout();
    layout->addLayout(colLayout1);
    layout->addStretch();
    layout->addLayout(colLayout2);
    layout->addStretch();

    this->setLayout(layout);
}

QLayout *OptionsPage::setupColumn1()
{
    // Traffic Group Box
    setupTrafficBox();

    // Protection Group Box
    setupProtectionBox();

    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    layout->addWidget(m_gbTraffic);
    layout->addWidget(m_gbProtection);
    layout->addStretch();

    return layout;
}

QLayout *OptionsPage::setupColumn2()
{
    // Programs Group Box
    setupProgBox();

    // VirusTotal Group Box
    setupVirusTotalBox();

    // Update Group Box
    setupUpdateBox();

    // Logs Group Box
    setupLogsBox();

    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    layout->addWidget(m_gbProg);
    layout->addWidget(m_gbVirusTotal);
    layout->addWidget(m_gbUpdate);
    layout->addWidget(m_gbLogs);
    layout->addStretch();

    return layout;
}

void OptionsPage::setupTrafficBox()
{
    // Filter Enabled
    m_cbFilterEnabled = ControlUtil::createCheckBox(conf().filterEnabled(), [&](bool checked) {
        conf().setFilterEnabled(checked);
        ctrl()->setFlagsEdited(FirewallConf::FlagFilterEnabled);
    });
    m_cbFilterEnabled->setObjectName("cbFilterEnabled");

    // Block Traffic
    auto blockTrafficLayout = setupBlockTrafficLayout();

    // Filter Mode
    auto filterModeLayout = setupFilterModeLayout();

    // Group Blocked
    m_cbGroupBlocked = ControlUtil::createCheckBox(conf().groupBlocked(), [&](bool checked) {
        conf().setGroupBlocked(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbGroupBlocked->setObjectName("cbGroupBlocked");

    // Speed Limiter Enabled
    m_cbSpeedLimiterEnabled =
            ControlUtil::createCheckBox(conf().speedLimiterEnabled(), [&](bool checked) {
                conf().setSpeedLimiterEnabled(checked);
                ctrl()->setFlagsEdited(FirewallConf::FlagSpeedLimiter);
            });
    m_cbSpeedLimiterEnabled->setObjectName("cbSpeedLimiterEnabled");

    // Proxy Enabled
    m_cbProxyEnabled = ControlUtil::createCheckBox(conf().proxyEnabled(), [&](bool checked) {
        conf().setProxyEnabled(checked);
        ctrl()->setFlagsEdited(FirewallConf::FlagProxyEnabled);
    });
    m_cbProxyEnabled->setObjectName("cbProxyEnabled");
    m_cbProxyEnabled->setEnabled(Proxy::isSupported());

    // Active Scenario
    m_scenarioInfo = new ScenarioInfo();

    // Timed Options
    setupTimedOptions();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbFilterEnabled);
    layout->addLayout(blockTrafficLayout);
    layout->addLayout(filterModeLayout);
    layout->addWidget(m_cbGroupBlocked);
    layout->addWidget(m_cbSpeedLimiterEnabled);
    layout->addWidget(m_cbProxyEnabled);
    layout->addWidget(m_scenarioInfo);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addWidget(m_lscFilterOffSeconds);
    layout->addWidget(m_lscAutoLearnSeconds);
    layout->addWidget(m_lscAskToConnectSeconds);

    m_gbTraffic = new QGroupBox();
    m_gbTraffic->setLayout(layout);

    connect(Fort::confManager(), &ConfManager::confChanged, this, &OptionsPage::updateTrafficFlags);
}

QLayout *OptionsPage::setupBlockTrafficLayout()
{
    m_labelBlockTraffic = ControlUtil::createLabel();

    m_comboBlockTraffic = ControlUtil::createComboBox(
            FirewallConf::blockTrafficNames(), [&](int index) { changeBlockTraffic(index); });
    m_comboBlockTraffic->setObjectName("comboBlockTraffic");
    m_comboBlockTraffic->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelBlockTraffic, m_comboBlockTraffic);
}

QLayout *OptionsPage::setupFilterModeLayout()
{
    m_labelFilterMode = ControlUtil::createLabel();

    m_comboFilterMode = ControlUtil::createComboBox(
            FirewallConf::filterModeNames(), [&](int index) { changeFilterMode(index); });
    m_comboFilterMode->setObjectName("comboFilterMode");
    m_comboFilterMode->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelFilterMode, m_comboFilterMode);
}

void OptionsPage::setupTimedOptions()
{
    m_lscFilterOffSeconds = createTimedOption(ini().filterOffSeconds(),
            iniValueSetter(&IniOptions::filterOffSeconds, &IniOptions::setFilterOffSeconds));
    m_lscFilterOffSeconds->setObjectName("lscFilterOffSeconds");

    m_lscAutoLearnSeconds = createTimedOption(ini().autoLearnSeconds(),
            iniValueSetter(&IniOptions::autoLearnSeconds, &IniOptions::setAutoLearnSeconds));
    m_lscAutoLearnSeconds->setObjectName("lscAutoLearnSeconds");

    m_lscAskToConnectSeconds = ControlUtil::createSpinCombo(
            { conf().askToConnectSeconds(), 1, askToConnectSecondsMax },
            SpinCombo::makeValuesList(askToConnectSecondsValues), {}, [&](int value) {
                if (conf().askToConnectSeconds() != value) {
                    conf().setAskToConnectSeconds(value);
                    ctrl()->setFlagsEdited();
                }
            });
    m_lscAskToConnectSeconds->setObjectName("lscAskToConnectSeconds");
}

LabelSpinCombo *OptionsPage::createTimedOption(
        int seconds, const std::function<void(int value)> &onValueChanged)
{
    return ControlUtil::createSpinCombo({ seconds, 0, timedOptionSecondsMax },
            SpinCombo::makeValuesList(timedOptionSecondsValues), {}, onValueChanged);
}

void OptionsPage::setupProtectionBox()
{
    m_cbBootFilter = ControlUtil::createCheckBox(conf().bootFilter(), [&](bool checked) {
        conf().setBootFilter(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbBootFilter->setObjectName("cbBootFilter");

    m_cbStealthMode = ControlUtil::createCheckBox(conf().stealthMode(), [&](bool checked) {
        conf().setStealthMode(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbStealthMode->setObjectName("cbStealthMode");

    m_cbNoServiceControl =
            createIniCheckBox(&IniOptions::noServiceControl, &IniOptions::setNoServiceControl);
    m_cbNoServiceControl->setObjectName("cbNoServiceControl");

    // Command Line
    auto cmdLineModeLayout = setupCmdLineModeLayout();

    m_cbCheckPasswordOnUninstall = createIniCheckBox(
            &IniOptions::checkPasswordOnUninstall, &IniOptions::setCheckPasswordOnUninstall);
    m_cbCheckPasswordOnUninstall->setObjectName("cbCheckPasswordOnUninstall");

    if (!Fort::settings()->hasMasterAdmin()) {
        m_cbCheckPasswordOnUninstall->setEnabled(false);
    }

    // Password Row
    auto passwordLayout = setupPasswordLayout();
    setupPasswordLock();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbBootFilter);
    layout->addWidget(m_cbStealthMode);
    layout->addWidget(m_cbNoServiceControl);
    layout->addLayout(cmdLineModeLayout);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addWidget(m_cbCheckPasswordOnUninstall);
    layout->addLayout(passwordLayout);
    layout->addWidget(m_btPasswordLock, 0, Qt::AlignCenter);

    m_gbProtection = new QGroupBox();
    m_gbProtection->setLayout(layout);

    // After the Password Lock button is in the box: a parentless widget shown is a window
    updatePasswordLock();
}

QLayout *OptionsPage::setupCmdLineModeLayout()
{
    m_labelCmdLineMode = ControlUtil::createLabel();

    m_comboCmdLineMode = ControlUtil::createComboBox(
            {}, iniValueSetter(&IniOptions::cmdLineMode, &IniOptions::setCmdLineMode));
    m_comboCmdLineMode->setObjectName("comboCmdLineMode");
    m_comboCmdLineMode->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelCmdLineMode, m_comboCmdLineMode);
}

QLayout *OptionsPage::setupPasswordLayout()
{
    m_cbPassword = ControlUtil::createCheckBox(Fort::settings()->hasPassword(), [&](bool checked) {
        if (checked) {
            m_editPassword->setFocus();
        } else {
            m_editPassword->clear();
        }

        ini().setHasPassword(checked);
        ctrl()->setIniEdited();
        setPasswordEdited(true);
    });
    m_cbPassword->setObjectName("cbPassword");

    setupEditPassword();

    auto layout = new QHBoxLayout();
    layout->setSpacing(6);
    layout->addWidget(m_cbPassword);
    layout->addWidget(m_editPassword);

    return layout;
}

void OptionsPage::setupEditPassword()
{
    m_editPassword = ControlUtil::createLineEdit(QString(), [&](const QString &text) {
        m_cbPassword->setChecked(!text.isEmpty());

        ini().setPassword(text);
        ctrl()->setIniEdited();
    });
    m_editPassword->setObjectName("editPassword");
    m_editPassword->setClearButtonEnabled(true);
    m_editPassword->setEchoMode(QLineEdit::Password);
    m_editPassword->setMaxLength(32);
    m_editPassword->setFixedWidth(200);
}

void OptionsPage::setupPasswordLock()
{
    m_btPasswordLock = ControlUtil::createToolButton(":/icons/lock_open.png", [&] {
        Fort::settings()->resetCheckedPassword();
        m_btPasswordLock->hide();
    });
    m_btPasswordLock->setObjectName("btPasswordLock");

    connect(Fort::settings(), &FortSettings::passwordCheckedChanged, this,
            &OptionsPage::updatePasswordLock);
}

void OptionsPage::setupProgBox()
{
    setupLogApp();

    m_cbRemoveLearntApps = createIniCheckBox(
            &IniOptions::progRemoveLearntApps, &IniOptions::setProgRemoveLearntApps);
    m_cbRemoveLearntApps->setObjectName("cbRemoveLearntApps");

    m_cbPurgeOnMounted =
            createIniCheckBox(&IniOptions::progPurgeOnMounted, &IniOptions::setProgPurgeOnMounted);
    m_cbPurgeOnMounted->setObjectName("cbPurgeOnMounted");

    // File Change Ask Mode
    auto fileChangeAskLayout = setupFileChangeAskLayout();

    // Layout
    auto layout = ControlUtil::createVLayoutByWidgets({ m_cbLogApp, ControlUtil::createSeparator(),
            m_cbRemoveLearntApps, m_cbPurgeOnMounted, ControlUtil::createSeparator() });
    layout->addLayout(fileChangeAskLayout);

    m_gbProg = new QGroupBox();
    m_gbProg->setLayout(layout);
}

void OptionsPage::setupLogApp()
{
    m_cbLogApp = ControlUtil::createCheckBox(conf().logApp(), [&](bool checked) {
        if (conf().logApp() != checked) {
            conf().setLogApp(checked);
            ctrl()->setFlagsEdited();
        }
    });
    m_cbLogApp->setObjectName("cbLogApp");

    m_cbLogApp->setFont(GuiUtil::fontBold());
}

QLayout *OptionsPage::setupFileChangeAskLayout()
{
    m_labelFileChangeAsk = ControlUtil::createLabel();

    m_comboFileChangeAsk = ControlUtil::createComboBox(
            {}, iniValueSetter(&IniOptions::fileChangeAskMode, &IniOptions::setFileChangeAskMode));
    m_comboFileChangeAsk->setObjectName("comboFileChangeAsk");
    m_comboFileChangeAsk->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelFileChangeAsk, m_comboFileChangeAsk);
}

void OptionsPage::setupVirusTotalBox()
{
    // Mode
    auto modeLayout = setupVirusTotalModeLayout();

    // API Key
    auto apiKeyLayout = setupVirusTotalApiKeyLayout();

    // Limits
    m_labelVirusTotalLimits = ControlUtil::createLabel();
    m_labelVirusTotalLimits->setWordWrap(true);

    // Layout
    auto layout = new QVBoxLayout();
    layout->addLayout(modeLayout);
    layout->addLayout(apiKeyLayout);
    layout->addWidget(m_labelVirusTotalLimits);

    m_gbVirusTotal = new QGroupBox();
    m_gbVirusTotal->setLayout(layout);
}

QLayout *OptionsPage::setupVirusTotalModeLayout()
{
    m_labelVirusTotalMode = ControlUtil::createLabel();

    m_comboVirusTotalMode = ControlUtil::createComboBox(
            {}, iniValueSetter(&IniOptions::virusTotalMode, &IniOptions::setVirusTotalMode));
    m_comboVirusTotalMode->setObjectName("comboVirusTotalMode");
    m_comboVirusTotalMode->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelVirusTotalMode, m_comboVirusTotalMode);
}

QLayout *OptionsPage::setupVirusTotalApiKeyLayout()
{
    m_labelVirusTotalApiKey = ControlUtil::createLabel();

    m_editVirusTotalApiKey = createVirusTotalApiKeyEdit(ini().virusTotalApiKey());

    connect(m_editVirusTotalApiKey, &QLineEdit::textChanged, this, [&] {
        setVirusTotalApiKeyEdited(true); // encrypted on saving
        ctrl()->setIniEdited();
    });

    return ControlUtil::createRowLayout(m_labelVirusTotalApiKey, m_editVirusTotalApiKey);
}

QLineEdit *OptionsPage::createVirusTotalApiKeyEdit(const QString &apiKey)
{
    auto c = new QLineEdit(apiKey);
    c->setObjectName("editVirusTotalApiKey");
    c->setClearButtonEnabled(true);
    c->setEchoMode(QLineEdit::Password);
    c->setFixedWidth(200);

    return c;
}

void OptionsPage::setupUpdateBox()
{
    m_cbUpdateKeepCurrentVersion = createIniCheckBox(
            &IniOptions::updateKeepCurrentVersion, &IniOptions::setUpdateKeepCurrentVersion);
    m_cbUpdateKeepCurrentVersion->setObjectName("cbUpdateKeepCurrentVersion");

    m_cbUpdateAutoDownload =
            createIniCheckBox(&IniOptions::updateAutoDownload, &IniOptions::setUpdateAutoDownload);
    m_cbUpdateAutoDownload->setObjectName("cbUpdateAutoDownload");

    m_cbUpdateAutoInstall =
            createIniCheckBox(&IniOptions::updateAutoInstall, &IniOptions::setUpdateAutoInstall);
    m_cbUpdateAutoInstall->setObjectName("cbUpdateAutoInstall");

    // Layout
    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_cbUpdateKeepCurrentVersion, m_cbUpdateAutoDownload, m_cbUpdateAutoInstall });

    m_gbUpdate = new QGroupBox();
    m_gbUpdate->setLayout(layout);
}

void OptionsPage::setupLogsBox()
{
    m_cbLogDebug = createIniCheckBox(&IniOptions::logDebug, &IniOptions::setLogDebug);
    m_cbLogDebug->setObjectName("cbLogDebug");

    m_cbLogConsole = createIniCheckBox(&IniOptions::logConsole, &IniOptions::setLogConsole);
    m_cbLogConsole->setObjectName("cbLogConsole");

    m_cbTraceEvents = ControlUtil::createCheckBox(conf().traceEvents(), [&](bool checked) {
        conf().setTraceEvents(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbTraceEvents->setObjectName("cbTraceEvents");

    auto layout =
            ControlUtil::createVLayoutByWidgets({ m_cbLogDebug, m_cbLogConsole, m_cbTraceEvents });

    m_gbLogs = new QGroupBox();
    m_gbLogs->setLayout(layout);
}

void OptionsPage::changeBlockTraffic(int index)
{
    if (conf().blockTrafficIndex() == index)
        return;

    conf().setBlockTrafficIndex(index);
    ctrl()->setFlagsEdited(FirewallConf::FlagBlockTraffic);

    m_comboBlockTraffic->setCurrentIndex(index);
}

void OptionsPage::changeFilterMode(int index)
{
    if (conf().filterMode() == index)
        return;

    conf().setFilterMode(FirewallConf::FilterMode(index));
    ctrl()->setFlagsEdited(FirewallConf::FlagFilterMode);

    m_comboFilterMode->setCurrentIndex(index);
}

void OptionsPage::updateTrafficFlags()
{
    const auto &savedConf = Fort::conf();

    updateFlagCheckBox(m_cbFilterEnabled, FirewallConf::FlagFilterEnabled,
            &FirewallConf::filterEnabled, &FirewallConf::setFilterEnabled);

    if (!conf().flagEdited(FirewallConf::FlagBlockTraffic)) {
        conf().setBlockTrafficIndex(savedConf.blockTrafficIndex());

        m_comboBlockTraffic->setCurrentIndex(conf().blockTrafficIndex());
    }

    if (!conf().flagEdited(FirewallConf::FlagFilterMode)) {
        conf().setFilterMode(savedConf.filterMode());

        m_comboFilterMode->setCurrentIndex(conf().filterMode());
    }

    updateFlagCheckBox(m_cbSpeedLimiterEnabled, FirewallConf::FlagSpeedLimiter,
            &FirewallConf::speedLimiterEnabled, &FirewallConf::setSpeedLimiterEnabled);
    updateFlagCheckBox(m_cbProxyEnabled, FirewallConf::FlagProxyEnabled,
            &FirewallConf::proxyEnabled, &FirewallConf::setProxyEnabled);

    // The default duration ends with the initial Auto-Learn
    m_lscAutoLearnSeconds->spinBox()->setValue(ini().autoLearnSeconds());
}

void OptionsPage::updatePasswordLock()
{
    m_btPasswordLock->setVisible(Fort::settings()->hasPassword()
            && Fort::settings()->passwordUnlockType() > FortSettings::UnlockWindow);

    retranslatePasswordLock();
}
