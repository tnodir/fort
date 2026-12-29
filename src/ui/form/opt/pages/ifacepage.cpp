#include "ifacepage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <form/controls/controlutil.h>
#include <form/controls/labelspin.h>
#include <form/controls/labelspincombo.h>
#include <form/controls/menuutil.h>
#include <form/controls/selector/fontselector.h>
#include <form/dialog/dialogutil.h>
#include <form/opt/optionscontroller.h>
#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <fortmanager.h>
#include <fortsettings.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

inline constexpr int trayMaxGroups = 16;

// Sync with IfacePage::retranslateMyIpCheckSeconds()
inline constexpr std::array myIpCheckSecondsValues = { 20, 3, 5, 10, 15, 30, 60 };
inline constexpr int myIpCheckSecondsMax = 3600; // 1 hour

void setAlertModeIcon(QCheckBox *cb, FirewallConf::FilterMode mode)
{
    cb->setIcon(IconCache::icon(FirewallConf::filterModeIconPaths().value(mode)));
}

void setAlertModeText(QCheckBox *cb, FirewallConf::FilterMode mode)
{
    cb->setText(FirewallConf::filterModeNames().value(mode));
}

}

IfacePage::IfacePage(OptionsController *ctrl, QWidget *parent) : OptBasePage(ctrl, parent)
{
    setupUi();
}

void IfacePage::onResetToDefault()
{
    changeLanguage(0);
    changeTheme(0);
    changeStyle(IniUser::styleDefault());
    m_editStyleSheet->clear();
    changeFont(IniUser::fontFamilyDefault(), IniUser::fontSizeDefault());
    m_listIconSize->spinBox()->setValue(IniUser::listIconSizeDefault());
    m_cbUseSystemLocale->setChecked(true);
    m_cbExcludeCapture->setChecked(false);

    m_cbHotKeysEnabled->setChecked(false);
    m_cbHotKeysGlobal->setChecked(true);

    // Reset Shortcuts
    for (int i = 0; i < HotKey::listCount; ++i) {
        const auto &key = HotKey::list[i];
        iniUser().setHotKeyValue(key, HotKey::defaultValue(key));
    }
    refreshEditShortcut();

    m_cbMainAutoShowWindow->setChecked(true);
    m_cbSplashVisible->setChecked(true);
    m_cbUpdateWindowIcons->setChecked(false);

    m_cbAppNotifyMessage->setChecked(false);
    m_cbAppAlertAutoShow->setChecked(true);
    m_cbAppAlertAutoLearn->setChecked(false);
    m_cbAppAlertBlockAll->setChecked(true);
    m_cbAppAlertAllowAll->setChecked(true);
    m_cbAppAlertAlwaysOnTop->setChecked(true);
    m_cbAppAlertAutoActive->setChecked(false);
    m_cbAppAlertAutoClear->setChecked(false);
    m_cbAppAlertSound->setChecked(true);
    m_cbSnoozeAlerts->setChecked(false);

    m_cbTrayShowIcon->setChecked(true);
    m_cbTrayShowDisabled->setChecked(true);
    m_cbTrayShowAlert->setChecked(true);
    m_cbTrayAnimateAlert->setChecked(true);

    m_spinTrayMaxGroups->setValue(trayMaxGroups);

    // Reset Tray Actions
    for (int i = 0; i < tray::ClickTypeCount; ++i) {
        TrayIcon::resetClickEventActionType(iniUser(), tray::ClickType(i));
    }
    refreshComboTrayAction();

    m_cbTraySwitchWindow->setChecked(false);
    m_cbTrayShowMyIp->setChecked(false);
    m_lscMyIpCheckSeconds->spinBox()->setValue(IniUser::myIpCheckSecondsDefault);

    m_cbConfirmTrayFlags->setChecked(false);
    m_cbConfirmQuit->setChecked(true);
}

void IfacePage::onEditResetted()
{
    // Language
    if (languageEdited()) {
        setLanguageEdited(false);
        translationManager()->switchLanguageByName(Fort::iniUser().language());
    }

    // Theme
    if (themeEdited()) {
        setThemeEdited(false);
        WindowManager::updateTheme(Fort::iniUser());
    }

    // Style
    if (styleEdited()) {
        setStyleEdited(false);
        WindowManager::updateStyle(Fort::iniUser());
    }

    // Style Sheet
    if (styleSheetEdited()) {
        setStyleSheetEdited(false);
        WindowManager::updateStyleSheet(Fort::iniUser());
    }

    // Font
    if (fontEdited()) {
        setFontEdited(false);
        WindowManager::updateFont(Fort::iniUser());
        refreshFontSelector();
    }

    // List Icon Size
    if (listIconSizeEdited()) {
        setListIconSizeEdited(false);
        WindowManager::updateListIconSize(Fort::iniUser());
    }
}

void IfacePage::onRetranslateUi()
{
    m_gbGlobal->setTitle(tr("Global"));
    m_gbHotKeys->setTitle(tr("Hot Keys"));
    m_gbMain->setTitle(tr("My Fort"));
    m_gbProg->setTitle(tr("Programs"));
    m_gbTray->setTitle(tr("Tray"));
    m_gbConfirmations->setTitle(tr("Action Confirmations"));

    m_labelLanguage->setText(tr("Language:"));
    retranslateComboLanguage();
    m_labelTheme->setText(tr("Theme:"));
    retranslateComboTheme();
    m_labelStyle->setText(tr("Style:"));
    retranslateComboStyle();
    m_labelStyleSheet->setText(tr("Style Sheet:"));
    m_btStyleSheet->setToolTip(tr("Select File"));
    m_labelFont->setText(tr("Font:"));
    m_fontSelector->retranslateUi();
    m_listIconSize->label()->setText(tr("Icon Size in Lists:"));
    m_cbUseSystemLocale->setText(tr("Use System Regional Settings"));
    m_cbExcludeCapture->setText(tr("Exclude from screen capture"));
    m_cbExcludeCapture->setToolTip(tr("Hide the windows from screenshots and screen recordings"));

    m_cbHotKeysEnabled->setText(tr("Enabled"));
    m_cbHotKeysGlobal->setText(tr("Global"));
    m_labelHotKey->setText(tr("Hot Key:"));
    m_labelShortcut->setText(tr("Shortcut:"));
    retranslateComboHotKey();
    refreshEditShortcut();

    m_cbMainAutoShowWindow->setText(tr("Auto-Show Window"));
    m_cbMainAutoShowWindow->setToolTip(tr("Auto-Show Window, when Tray Icon is hidden"));
    m_cbSplashVisible->setText(tr("Show Splash screen on startup"));
    m_cbUpdateWindowIcons->setText(tr("Show the current state in the windows' icons"));
    m_cbUpdateWindowIcons->setToolTip(
            tr("Fort's windows' icons follow the tray icon's state (Filter Mode, alerts)"));

    m_cbAppNotifyMessage->setText(tr("Use System Notifications for New Programs"));
    m_cbAppAlertAutoShow->setText(tr("Auto-Show Alert Window for New Programs"));
    m_btAlertModes->setToolTip(tr("Alert Modes"));
    setAlertModeText(m_cbAppAlertAutoLearn, FirewallConf::ModeAutoLearn);
    setAlertModeText(m_cbAppAlertBlockAll, FirewallConf::ModeBlockAll);
    setAlertModeText(m_cbAppAlertAllowAll, FirewallConf::ModeAllowAll);
    m_cbAppAlertAlwaysOnTop->setText(tr("Alert Window is Always on top"));
    m_cbAppAlertAutoActive->setText(tr("Auto-focus Alert Window"));
    m_cbAppAlertAutoActive->setToolTip(tr("Auto-focus the alert window, when it's shown"));
    m_cbAppAlertAutoClear->setText(tr("Auto-Clear alerts on window close"));
    m_cbAppAlertAutoClear->setToolTip(
            tr("Clear the alert marks, when the Programs window is closed"));
    m_cbAppAlertSound->setText(tr("Sound Alert"));
    m_cbSnoozeAlerts->setText(tr("Snooze Alerts"));
    m_cbSnoozeAlerts->setToolTip(
            tr("Like turning off Auto-Show Alert Window for New Programs, but quick to "
               "switch back"));

    m_cbTrayShowIcon->setText(tr("Show Icon"));
    m_cbTrayShowDisabled->setText(tr("Show Disabled Icon"));
    m_cbTrayShowAlert->setText(tr("Show Alert Icon"));
    m_cbTrayAnimateAlert->setText(tr("Animate Alert Icon"));
    m_labelTrayMaxGroups->setText(tr("Maximum count of Groups in menu:"));
    m_labelTrayEvent->setText(tr("Event:"));
    m_labelTrayAction->setText(tr("Action:"));
    retranslateComboTrayEvent();
    retranslateComboTrayAction();
    refreshComboTrayAction();

    m_cbTraySwitchWindow->setText(tr("Switch Window visibility"));
    m_cbTrayShowMyIp->setText(tr("Show My IP"));
    m_cbTrayShowMyIp->setToolTip(
            tr("Request the public IP address from ip-api.com on showing the tray icon's popup"));
    retranslateMyIpCheckSeconds();

    m_cbConfirmTrayFlags->setText(tr("Operations from Tray Menu"));
    m_cbConfirmQuit->setText(tr("Quit"));
}

void IfacePage::retranslateComboLanguage()
{
    ControlUtil::setComboBoxTexts(m_comboLanguage, translationManager()->displayLabels(),
            translationManager()->language());
}

void IfacePage::retranslateComboTheme()
{
    // Sync with Qt::ColorScheme
    const QStringList list = { tr("System"), tr("Light"), tr("Dark") };

    ControlUtil::setComboBoxTexts(m_comboTheme, list);

    updateTheme();
}

void IfacePage::retranslateComboStyle()
{
    const QStringList list = { IniUser::styleDefault(), "Windows11", "WindowsVista", "Windows" };

    ControlUtil::setComboBoxTexts(m_comboStyle, list);

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    ControlUtil::setComboBoxItemsEnabled(m_comboStyle, /*enabled=*/false, 1, 2);
#endif

    updateStyle();
}

void IfacePage::retranslateComboHotKey()
{
    // Sync with TrayMenu::retranslateUi() & HotKey::list[]
    QStringList list = {
        TrayMenu::tr("My Fort"),
        TrayMenu::tr("Programs"),
        TrayMenu::tr("Options"),
        TrayMenu::tr("Rules"),
        TrayMenu::tr("Zones"),
        TrayMenu::tr("Groups"),
        TrayMenu::tr("Speed Limits"),
        TrayMenu::tr("Proxies"),
        TrayMenu::tr("Interfaces"),
        TrayMenu::tr("Time Periods"),
        TrayMenu::tr("Scenarios"),
        TrayMenu::tr("Services"),
        TrayMenu::tr("Traffic"),
        TrayMenu::tr("Activity"),
        TrayMenu::tr("Connections"),
        TrayMenu::tr("Connections History"),
        TrayMenu::tr("Filter Simulator"),
        TrayMenu::tr("Traffic Graph"),
        TrayMenu::tr("Filter Enabled"),
        TrayMenu::tr("Snooze Alerts"),
    };

    const auto blockTraffic = tr("Block Traffic:");
    for (const auto &name : FirewallConf::blockTrafficNames()) {
        list.append(blockTraffic + ' ' + name);
    }

    const auto filterMode = tr("Filter Mode:");
    for (const auto &name : FirewallConf::filterModeNames()) {
        list.append(filterMode + ' ' + name);
    }

    list.append({
            TrayMenu::tr("Group Modifier"),
            TrayMenu::tr("Rule Modifier"),
            TrayMenu::tr("Quit"),
    });

    const int currentIndex = qMax(m_comboHotKey->currentIndex(), 0);

    ControlUtil::setComboBoxTexts(m_comboHotKey, list, currentIndex);
}

void IfacePage::retranslateMyIpCheckSeconds()
{
    m_lscMyIpCheckSeconds->label()->setText(tr("My IP check interval:"));
    m_lscMyIpCheckSeconds->setToolTip(
            tr("A shorter interval notices a change sooner, but makes more connections.\n"
               "ip-api.com allows 45 requests per minute from an IP address."));

    // Sync with myIpCheckSecondsValues
    m_lscMyIpCheckSeconds->setNames({ tr("Custom"), tr("3 seconds"), tr("5 seconds"),
            tr("10 seconds"), tr("15 seconds"), tr("30 seconds"), tr("1 minute") });
    m_lscMyIpCheckSeconds->spinBox()->setSuffix(tr(" second(s)"));
}

void IfacePage::retranslateComboTrayEvent()
{
    // Sync with TrayIcon::ClickType
    const QStringList list = {
        tr("Single Click"),
        tr("Ctrl + Single Click"),
        tr("Alt + Single Click"),
        tr("Double Click"),
        tr("Middle Click"),
        tr("Right Click"),
    };

    const int currentIndex = qMax(m_comboTrayEvent->currentIndex(), 0);

    ControlUtil::setComboBoxTexts(m_comboTrayEvent, list, currentIndex);
}

void IfacePage::retranslateComboTrayAction()
{
    const tray::ActionType type = tray::ActionNone; // to find the enum usages
    Q_UNUSED(type);

    // Sync with TrayIcon::ActionType
    const QStringList list = {
        tr("Show My Fort"),
        tr("Show Programs"),
        tr("Show Programs Or Alert Window"),
        tr("Show Options"),
        tr("Show Traffic"),
        tr("Show Connections"),
        tr("Show/Hide Traffic Graph"),
        tr("Show Activity"),
        tr("Switch Filter Enabled"),
        tr("Switch Snooze Alerts"),
        tr("Show Block Traffic Menu"),
        tr("Show Filter Mode Menu"),
        tr("Show Tray Menu"),
        tr("Ignore"),
    };

    ControlUtil::setComboBoxTexts(m_comboTrayAction, list, /*currentIndex=*/-1);
}

void IfacePage::setupUi()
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

QLayout *IfacePage::setupColumn1()
{
    // Global Group Box
    setupGlobalBox();

    // Hot Keys Group Box
    setupHotKeysBox();

    // Main Group Box
    setupMainBox();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_gbGlobal, m_gbHotKeys, m_gbMain, /*stretch*/ nullptr });
    layout->setSpacing(10);

    return layout;
}

QLayout *IfacePage::setupColumn2()
{
    // Programs Group Box
    setupProgBox();

    // Tray Group Box
    setupTrayBox();

    // Confirmations Group Box
    setupConfirmationsBox();

    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_gbProg, m_gbTray, m_gbConfirmations, /*stretch*/ nullptr });
    layout->setSpacing(10);

    return layout;
}

void IfacePage::setupGlobalBox()
{
    // Language Row
    auto langLayout = setupLangLayout();

    // Theme Row
    auto themeLayout = setupThemeLayout();

    // Style Row
    auto styleLayout = setupStyleLayout();

    // Style Sheet Row
    auto styleSheetLayout = setupStyleSheetLayout();

    // Font Row
    auto fontLayout = setupFontLayout();

    // List Icon Size Row
    setupListIconSize();

    m_cbUseSystemLocale = createIniUserCheckBox(
            &IniUser::useSystemLocale, &IniUser::setUseSystemLocale, /*flagsChanged=*/true);
    m_cbUseSystemLocale->setObjectName("cbUseSystemLocale");

    m_cbExcludeCapture =
            createIniUserCheckBox(&IniUser::excludeFromCapture, &IniUser::setExcludeFromCapture);
    m_cbExcludeCapture->setObjectName("cbExcludeCapture");

    auto layout = new QVBoxLayout();
    layout->addLayout(langLayout);
    layout->addLayout(themeLayout);
    layout->addLayout(styleLayout);
    layout->addLayout(styleSheetLayout);
    layout->addLayout(fontLayout);
    layout->addWidget(m_listIconSize);
    layout->addWidget(m_cbUseSystemLocale);
    layout->addWidget(m_cbExcludeCapture);

    m_gbGlobal = new QGroupBox();
    m_gbGlobal->setLayout(layout);
}

QLayout *IfacePage::setupLangLayout()
{
    // Language Label
    m_labelLanguage = ControlUtil::createLabel();

    // Language Combobox
    m_comboLanguage = ControlUtil::createComboBox({}, [&](int index) { changeLanguage(index); });
    m_comboLanguage->setObjectName("comboLanguage");
    m_comboLanguage->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelLanguage, m_comboLanguage);
}

void IfacePage::changeLanguage(int index)
{
    if (translationManager()->language() == index)
        return;

    if (!translationManager()->switchLanguage(index))
        return;

    setLanguageEdited(true);
    iniUser().setLanguage(translationManager()->languageName());
    ctrl()->setIniUserEdited();
}

QLayout *IfacePage::setupThemeLayout()
{
    m_labelTheme = ControlUtil::createLabel();

    m_comboTheme = ControlUtil::createComboBox({}, [&](int index) { changeTheme(index); });
    m_comboTheme->setObjectName("comboTheme");
    m_comboTheme->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelTheme, m_comboTheme);
}

void IfacePage::changeTheme(int colorScheme)
{
    const auto theme = IniUser::colorSchemeName(colorScheme);

    if (iniUser().theme() == theme)
        return;

    setThemeEdited(true);
    iniUser().setTheme(theme);
    ctrl()->setIniUserEdited();

    WindowManager::updateTheme(iniUser());

    updateTheme();
}

QLayout *IfacePage::setupStyleLayout()
{
    m_labelStyle = ControlUtil::createLabel();

    m_comboStyle = ControlUtil::createComboBox(
            {}, [&](int index) { changeStyle(m_comboStyle->itemText(index)); });
    m_comboStyle->setObjectName("comboStyle");
    m_comboStyle->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelStyle, m_comboStyle);
}

void IfacePage::changeStyle(const QString &style)
{
    if (iniUser().style() == style)
        return;

    setStyleEdited(true);
    iniUser().setStyle(style);
    ctrl()->setIniUserEdited();

    WindowManager::updateStyle(iniUser());

    updateStyle();
}

QLayout *IfacePage::setupStyleSheetLayout()
{
    m_labelStyleSheet = ControlUtil::createLabel();

    m_editStyleSheet =
            ControlUtil::createLineEdit(iniUser().styleSheetPath(), [&](const QString &text) {
                if (iniUser().styleSheetPath() != text) {
                    setStyleSheetEdited(true);
                    iniUser().setStyleSheetPath(text);
                    ctrl()->setIniUserEdited();

                    WindowManager::updateStyleSheet(iniUser());
                }
            });
    m_editStyleSheet->setObjectName("editStyleSheet");
    m_editStyleSheet->setClearButtonEnabled(true);

    m_btStyleSheet = ControlUtil::createIconToolButton(":/icons/folder.png", [&] {
        const auto filePath = DialogUtil::getOpenFileName(m_labelStyleSheet->text(),
                m_editStyleSheet->text(), tr("Style Sheets (*.qss);;All files (*.*)"));

        if (filePath.isEmpty())
            return;

        m_editStyleSheet->setText(FileUtil::toNativeSeparators(filePath));
    });
    m_btStyleSheet->setObjectName("btStyleSheet");

    auto layout = ControlUtil::createHLayout();
    layout->addWidget(m_labelStyleSheet);
    layout->addWidget(m_editStyleSheet, 1);
    layout->addWidget(m_btStyleSheet);

    return layout;
}

QLayout *IfacePage::setupFontLayout()
{
    m_labelFont = ControlUtil::createLabel();

    m_fontSelector = new FontSelector();
    m_fontSelector->setObjectName("fontSelector");
    m_fontSelector->setDefaultFont(QFont(IniUser::fontFamilyDefault(), IniUser::fontSizeDefault()));
    m_fontSelector->setFixedWidth(200);

    refreshFontSelector();

    connect(m_fontSelector, &FontSelector::fontSelected, this,
            [&](const QFont &font) { changeFont(font.family(), font.pointSize()); });

    return ControlUtil::createRowLayout(m_labelFont, m_fontSelector);
}

void IfacePage::changeFont(const QString &family, int pointSize)
{
    if (iniUser().fontFamily() == family && iniUser().fontSize() == pointSize)
        return;

    setFontEdited(true);
    iniUser().setFontFamily(family);
    iniUser().setFontSize(pointSize);
    ctrl()->setIniUserEdited();

    WindowManager::updateFont(iniUser());

    refreshFontSelector();
}

void IfacePage::refreshFontSelector()
{
    m_fontSelector->setSelectedFont(QFont(iniUser().fontFamily(), iniUser().fontSize()));
}

void IfacePage::setupListIconSize()
{
    m_listIconSize =
            ControlUtil::createSpin({ iniUser().listIconSize(), 16, 48 }, " px", [&](int v) {
                if (iniUser().listIconSize() != v) {
                    setListIconSizeEdited(true);
                    iniUser().setListIconSize(v);
                    ctrl()->setIniUserEdited();

                    WindowManager::updateListIconSize(iniUser());
                }
            });
    m_listIconSize->setObjectName("listIconSize");

    m_listIconSize->spinBox()->setFixedWidth(70);
}

void IfacePage::setupHotKeysBox()
{
    m_cbHotKeysEnabled = createIniUserCheckBox(
            &IniUser::hotKeyEnabled, &IniUser::setHotKeyEnabled, /*flagsChanged=*/true);
    m_cbHotKeysEnabled->setObjectName("cbHotKeysEnabled");

    m_cbHotKeysGlobal = createIniUserCheckBox(
            &IniUser::hotKeyGlobal, &IniUser::setHotKeyGlobal, /*flagsChanged=*/true);
    m_cbHotKeysGlobal->setObjectName("cbHotKeysGlobal");

    // Hot Keys Combo & Edit Rows
    auto comboLayout = setupComboHotKeyLayout();
    auto editLayout = setupEditShortcutLayout();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbHotKeysEnabled);
    layout->addWidget(m_cbHotKeysGlobal);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addLayout(comboLayout);
    layout->addLayout(editLayout);

    m_gbHotKeys = new QGroupBox();
    m_gbHotKeys->setLayout(layout);
}

void IfacePage::refreshEditShortcut()
{
    const auto &key = HotKey::list[m_comboHotKey->currentIndex()];

    m_editShortcut->setKeySequence(iniUser().hotKeyValue(key));
}

QLayout *IfacePage::setupComboHotKeyLayout()
{
    m_labelHotKey = ControlUtil::createLabel();

    m_comboHotKey = ControlUtil::createComboBox(
            QStringList(), [&](int /*index*/) { refreshEditShortcut(); });
    m_comboHotKey->setObjectName("comboHotKey");
    m_comboHotKey->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelHotKey, m_comboHotKey);
}

QLayout *IfacePage::setupEditShortcutLayout()
{
    m_labelShortcut = ControlUtil::createLabel();

    m_editShortcut = new QKeySequenceEdit();
    m_editShortcut->setObjectName("editShortcut");
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    m_editShortcut->setClearButtonEnabled(true);
#endif
    m_editShortcut->setFixedWidth(200);

    const auto onEditShortcut = [&](const QKeySequence &shortcut) {
        const auto &key = HotKey::list[m_comboHotKey->currentIndex()];
        const auto value = shortcut.toString();

        if (value == iniUser().hotKeyValue(key))
            return;

        iniUser().setHotKeyValue(key, value);
        ctrl()->setIniUserEdited();
    };

    connect(m_editShortcut, &QKeySequenceEdit::editingFinished,
            [=, this] { onEditShortcut(m_editShortcut->keySequence()); });

    connect(m_editShortcut, &QKeySequenceEdit::keySequenceChanged,
            [=, this](const QKeySequence &shortcut) {
                if (shortcut.isEmpty()) {
                    onEditShortcut({});
                }
            });

    return ControlUtil::createRowLayout(m_labelShortcut, m_editShortcut);
}

void IfacePage::setupMainBox()
{
    m_cbMainAutoShowWindow = createIniUserCheckBox(
            &IniUser::mainWindowAutoShowWindow, &IniUser::setMainWindowAutoShowWindow);
    m_cbMainAutoShowWindow->setObjectName("cbMainAutoShowWindow");

    m_cbSplashVisible =
            createIniUserCheckBox(&IniUser::splashWindowVisible, &IniUser::setSplashWindowVisible);
    m_cbSplashVisible->setObjectName("cbSplashVisible");

    m_cbUpdateWindowIcons =
            createIniUserCheckBox(&IniUser::updateWindowIcons, &IniUser::setUpdateWindowIcons);
    m_cbUpdateWindowIcons->setObjectName("cbUpdateWindowIcons");

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbMainAutoShowWindow);
    layout->addWidget(m_cbSplashVisible);
    layout->addWidget(m_cbUpdateWindowIcons);

    m_gbMain = new QGroupBox();
    m_gbMain->setLayout(layout);
}

void IfacePage::setupProgBox()
{
    m_cbAppNotifyMessage =
            createIniUserCheckBox(&IniUser::progNotifyMessage, &IniUser::setProgNotifyMessage);
    m_cbAppNotifyMessage->setObjectName("cbAppNotifyMessage");

    // Alert layout
    auto alertLayout = setupAlertLayout();

    m_cbAppAlertAlwaysOnTop = createIniUserCheckBox(
            &IniUser::progAlertWindowAlwaysOnTop, &IniUser::setProgAlertWindowAlwaysOnTop);
    m_cbAppAlertAlwaysOnTop->setObjectName("cbAppAlertAlwaysOnTop");

    m_cbAppAlertAutoActive = createIniUserCheckBox(
            &IniUser::progAlertWindowAutoActive, &IniUser::setProgAlertWindowAutoActive);
    m_cbAppAlertAutoActive->setObjectName("cbAppAlertAutoActive");

    m_cbAppAlertAutoClear = createIniUserCheckBox(
            &IniUser::progWindowAutoClearAlerts, &IniUser::setProgWindowAutoClearAlerts);
    m_cbAppAlertAutoClear->setObjectName("cbAppAlertAutoClear");

    m_cbAppAlertSound =
            createIniUserCheckBox(&IniUser::progAlertSound, &IniUser::setProgAlertSound);
    m_cbAppAlertSound->setObjectName("cbAppAlertSound");

    m_cbSnoozeAlerts =
            createIniUserCheckBox(&IniUser::progSnoozeAlerts, &IniUser::setProgSnoozeAlerts);
    m_cbSnoozeAlerts->setObjectName("cbSnoozeAlerts");

    // Layout
    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbAppNotifyMessage);
    layout->addLayout(alertLayout);
    layout->addWidget(m_cbAppAlertAlwaysOnTop);
    layout->addWidget(m_cbAppAlertAutoActive);
    layout->addWidget(m_cbAppAlertAutoClear);
    layout->addWidget(m_cbAppAlertSound);
    layout->addWidget(m_cbSnoozeAlerts);

    m_gbProg = new QGroupBox();
    m_gbProg->setLayout(layout);
}

QLayout *IfacePage::setupAlertLayout()
{
    m_cbAppAlertAutoShow = createIniUserCheckBox(
            &IniUser::progAlertWindowAutoShow, &IniUser::setProgAlertWindowAutoShow);
    m_cbAppAlertAutoShow->setObjectName("cbAppAlertAutoShow");

    // Alert Modes Box
    setupAlertModes();

    auto layout = ControlUtil::createRowLayout(m_cbAppAlertAutoShow, m_btAlertModes);

    return layout;
}

void IfacePage::setupAlertModes()
{
    m_cbAppAlertAutoLearn = createIniUserCheckBox(
            &IniUser::progAlertWindowAutoLearn, &IniUser::setProgAlertWindowAutoLearn);
    m_cbAppAlertAutoLearn->setObjectName("cbAppAlertAutoLearn");
    setAlertModeIcon(m_cbAppAlertAutoLearn, FirewallConf::ModeAutoLearn);

    m_cbAppAlertBlockAll = createIniUserCheckBox(
            &IniUser::progAlertWindowBlockAll, &IniUser::setProgAlertWindowBlockAll);
    m_cbAppAlertBlockAll->setObjectName("cbAppAlertBlockAll");
    setAlertModeIcon(m_cbAppAlertBlockAll, FirewallConf::ModeBlockAll);

    m_cbAppAlertAllowAll = createIniUserCheckBox(
            &IniUser::progAlertWindowAllowAll, &IniUser::setProgAlertWindowAllowAll);
    m_cbAppAlertAllowAll->setObjectName("cbAppAlertAllowAll");
    setAlertModeIcon(m_cbAppAlertAllowAll, FirewallConf::ModeAllowAll);

    // Setup Alert Modes Button
    setupAlertModesButton();
}

void IfacePage::setupAlertModesButton()
{
    // Menu
    auto layout = ControlUtil::createVLayoutByWidgets(
            { m_cbAppAlertAutoLearn, m_cbAppAlertBlockAll, m_cbAppAlertAllowAll });

    auto menu = MenuUtil::createMenuByLayout(layout, this);

    m_btAlertModes = ControlUtil::createButton(":/icons/widgets.png");
    m_btAlertModes->setObjectName("btAlertModes");
    m_btAlertModes->setMenu(menu);

    // Refresh Alert Modes Button
    const auto refreshAlertModes = [&] {
        m_btAlertModes->setEnabled(m_cbAppAlertAutoShow->isChecked());
    };

    refreshAlertModes();

    connect(m_cbAppAlertAutoShow, &QCheckBox::toggled, this, refreshAlertModes);
}

void IfacePage::setupTrayBox()
{
    m_cbTrayShowIcon = createIniUserCheckBox(
            &IniUser::trayShowIcon, &IniUser::setTrayShowIcon, /*flagsChanged=*/true);
    m_cbTrayShowIcon->setObjectName("cbTrayShowIcon");

    m_cbTrayShowDisabled =
            createIniUserCheckBox(&IniUser::trayShowDisabled, &IniUser::setTrayShowDisabled);
    m_cbTrayShowDisabled->setObjectName("cbTrayShowDisabled");

    m_cbTrayShowAlert = createIniUserCheckBox(&IniUser::trayShowAlert, &IniUser::setTrayShowAlert);
    m_cbTrayShowAlert->setObjectName("cbTrayShowAlert");

    m_cbTrayAnimateAlert =
            createIniUserCheckBox(&IniUser::trayAnimateAlert, &IniUser::setTrayAnimateAlert);
    m_cbTrayAnimateAlert->setObjectName("cbTrayAnimateAlert");

    // Tray Max. Groups Row
    auto maxGroupsLayout = setupTrayMaxGroupsLayout();

    // Tray Event & Action Rows
    auto eventLayout = setupTrayEventLayout();
    auto actionLayout = setupTrayActionLayout();

    m_cbTraySwitchWindow =
            createIniUserCheckBox(&IniUser::traySwitchWindow, &IniUser::setTraySwitchWindow);
    m_cbTraySwitchWindow->setObjectName("cbTraySwitchWindow");

    m_cbTrayShowMyIp = createIniUserCheckBox(&IniUser::trayShowMyIp, &IniUser::setTrayShowMyIp);
    m_cbTrayShowMyIp->setObjectName("cbTrayShowMyIp");

    // My IP Check Interval
    setupMyIpCheckSeconds();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbTrayShowIcon);
    layout->addWidget(m_cbTrayShowDisabled);
    layout->addWidget(m_cbTrayShowAlert);
    layout->addWidget(m_cbTrayAnimateAlert);
    layout->addLayout(maxGroupsLayout);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addLayout(eventLayout);
    layout->addLayout(actionLayout);
    layout->addWidget(m_cbTraySwitchWindow);
    layout->addWidget(ControlUtil::createSeparator());
    layout->addWidget(m_cbTrayShowMyIp);
    layout->addWidget(m_lscMyIpCheckSeconds);

    m_gbTray = new QGroupBox();
    m_gbTray->setLayout(layout);
}

QLayout *IfacePage::setupTrayMaxGroupsLayout()
{
    m_labelTrayMaxGroups = ControlUtil::createLabel();

    m_spinTrayMaxGroups = ControlUtil::createSpinBox();
    m_spinTrayMaxGroups->setObjectName("spinTrayMaxGroups");
    m_spinTrayMaxGroups->setFixedWidth(70);

    m_spinTrayMaxGroups->setRange(0, trayMaxGroups);
    m_spinTrayMaxGroups->setValue(iniUser().trayMaxGroups(trayMaxGroups));

    connect(m_spinTrayMaxGroups, QOverload<int>::of(&QSpinBox::valueChanged), [&](int v) {
        iniUser().setTrayMaxGroups(v);
        ctrl()->setIniUserEdited();
    });

    return ControlUtil::createRowLayout(m_labelTrayMaxGroups, m_spinTrayMaxGroups);
}

void IfacePage::setupMyIpCheckSeconds()
{
    m_lscMyIpCheckSeconds = ControlUtil::createSpinCombo(
            { iniUser().myIpCheckSeconds(), IniUser::myIpCheckSecondsMin, myIpCheckSecondsMax },
            SpinCombo::makeValuesList(myIpCheckSecondsValues), {}, [&](int value) {
                iniUser().setMyIpCheckSeconds(value);
                ctrl()->setIniUserEdited();
            });
    m_lscMyIpCheckSeconds->setObjectName("lscMyIpCheckSeconds");
}

void IfacePage::refreshComboTrayAction()
{
    const tray::ClickType clickType =
            static_cast<tray::ClickType>(m_comboTrayEvent->currentIndex());

    const tray::ActionType actionType = TrayIcon::clickEventActionType(iniUser(), clickType);

    m_comboTrayAction->setCurrentIndex(actionType);
}

QLayout *IfacePage::setupTrayEventLayout()
{
    m_labelTrayEvent = ControlUtil::createLabel();

    m_comboTrayEvent = ControlUtil::createComboBox(
            QStringList(), [&](int /*index*/) { refreshComboTrayAction(); });
    m_comboTrayEvent->setObjectName("comboTrayEvent");
    m_comboTrayEvent->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelTrayEvent, m_comboTrayEvent);
}

QLayout *IfacePage::setupTrayActionLayout()
{
    m_labelTrayAction = ControlUtil::createLabel();

    m_comboTrayAction = ControlUtil::createComboBox(QStringList(), [&](int index) {
        const tray::ClickType clickType =
                static_cast<tray::ClickType>(m_comboTrayEvent->currentIndex());
        const tray::ActionType actionType = static_cast<tray::ActionType>(index);

        TrayIcon::setClickEventActionType(iniUser(), clickType, actionType);
        ctrl()->setIniUserEdited(true);
    });
    m_comboTrayAction->setObjectName("comboTrayAction");
    m_comboTrayAction->setFixedWidth(200);

    return ControlUtil::createRowLayout(m_labelTrayAction, m_comboTrayAction);
}

void IfacePage::setupConfirmationsBox()
{
    m_cbConfirmTrayFlags =
            createIniUserCheckBox(&IniUser::confirmTrayFlags, &IniUser::setConfirmTrayFlags);
    m_cbConfirmTrayFlags->setObjectName("cbConfirmTrayFlags");
    m_cbConfirmQuit = createIniUserCheckBox(&IniUser::confirmQuit, &IniUser::setConfirmQuit);
    m_cbConfirmQuit->setObjectName("cbConfirmQuit");

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbConfirmTrayFlags);
    layout->addWidget(m_cbConfirmQuit);

    m_gbConfirmations = new QGroupBox();
    m_gbConfirmations->setLayout(layout);
}

void IfacePage::updateTheme()
{
    const auto colorScheme = IniUser::colorSchemeByName(iniUser().theme());
    m_comboTheme->setCurrentIndex(colorScheme);
}

void IfacePage::updateStyle()
{
    const auto style = iniUser().style();
    m_comboStyle->setCurrentText(style);
}
