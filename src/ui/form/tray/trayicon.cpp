#include "trayicon.h"

#include <QApplication>
#include <QMenu>
#include <QTimer>

#include <algorithm>

#include <conf/addressgroup.h>
#include <conf/confappmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confrulemanager.h>
#include <conf/firewallconf.h>
#include <driver/drivermanager.h>
#include <form/controls/clickablemenu.h>
#include <form/controls/controlutil.h>
#include <form/controls/nativewindow.h>
#include <form/form_types.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/hotkeymanager.h>
#include <manager/windowmanager.h>
#include <model/grouplistmodel.h>
#include <stat/pendingconnmanager.h>
#include <user/inigraph.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/osutil.h>
#include <util/window/widgetwindow.h>

#include "traycontroller.h"

using namespace Fort;

namespace {

inline constexpr int MAX_FKEY_COUNT = 12;
inline constexpr int MAX_GROUP_FLAG_ACTIONS_COUNT = 16;
inline constexpr int MAX_RULE_ACTIONS_COUNT = 8;

const QList<const char *> blockTrafficIniKeys = {
    HotKey::blockTrafficOff,
    HotKey::blockInetTraffic,
    HotKey::blockLanTraffic,
    HotKey::blockInetLanTraffic,
    HotKey::blockTraffic,
};

const QList<const char *> filterModeIniKeys = {
    HotKey::filterModeAutoLearn,
    HotKey::filterModeAskToConnect,
    HotKey::filterModeBlock,
    HotKey::filterModeAllow,
    HotKey::filterModeIgnore,
};

const QString eventSingleClick = QStringLiteral("singleClick");
const QString eventCtrlSingleClick = QStringLiteral("ctrlSingleClick");
const QString eventAltSingleClick = QStringLiteral("altSingleClick");
const QString eventDoubleClick = QStringLiteral("doubleClick");
const QString eventMiddleClick = QStringLiteral("middleClick");
const QString eventRightClick = QStringLiteral("rightClick");

const QString actionShowMain = QStringLiteral("Main");
const QString actionShowPrograms = QStringLiteral("Programs");
const QString actionShowProgramsOrAlert = QStringLiteral("ProgramsOrAlert");
const QString actionShowOptions = QStringLiteral("Options");
const QString actionShowTraffic = QStringLiteral("Traffic");
const QString actionShowConnections = QStringLiteral("Connections");
const QString actionShowTrafficGraph = QStringLiteral("TrafficGraph");
const QString actionShowActivity = QStringLiteral("Activity");
const QString actionSwitchFilterEnabled = QStringLiteral("FilterEnabled");
const QString actionSwitchSnoozeAlerts = QStringLiteral("SnoozeAlerts");
const QString actionShowBlockTrafficMenu = QStringLiteral("BlockTrafficMenu");
const QString actionShowFilterModeMenu = QStringLiteral("FilterModeMenu");
const QString actionShowTrayMenu = QStringLiteral("TrayMenu");
const QString actionIgnore = QStringLiteral("Ignore");

QString clickNameByType(tray::ClickType clickType)
{
    switch (clickType) {
    case tray::SingleClick:
        return eventSingleClick;
    case tray::CtrlSingleClick:
        return eventCtrlSingleClick;
    case tray::AltSingleClick:
        return eventAltSingleClick;
    case tray::DoubleClick:
        return eventDoubleClick;
    case tray::MiddleClick:
        return eventMiddleClick;
    case tray::RightClick:
        return eventRightClick;
    default:
        return QString();
    }
}

QString actionNameByType(tray::ActionType actionType)
{
    static const QString actionNames[] = {
        actionShowMain,
        actionShowPrograms,
        actionShowProgramsOrAlert,
        actionShowOptions,
        actionShowTraffic,
        actionShowConnections,
        actionShowTrafficGraph,
        actionShowActivity,
        actionSwitchFilterEnabled,
        actionSwitchSnoozeAlerts,
        actionShowBlockTrafficMenu,
        actionShowFilterModeMenu,
        actionShowTrayMenu,
        actionIgnore,
    };

    if (actionType > tray::ActionNone && actionType < tray::ActionTypeCount) {
        return actionNames[actionType];
    }

    return {};
}

tray::ActionType actionTypeByName(const QString &name)
{
    static const QHash<QString, tray::ActionType> actionTypeNamesMap = {
        { actionShowMain, tray::ActionShowMain },
        { QStringLiteral("Home"), tray::ActionShowMain }, // COMPAT: v3.21.1
        { actionShowPrograms, tray::ActionShowPrograms },
        { actionShowProgramsOrAlert, tray::ActionShowProgramsOrAlert },
        { actionShowOptions, tray::ActionShowOptions },
        { actionShowTraffic, tray::ActionShowTraffic },
        { actionShowConnections, tray::ActionShowConnections },
        { QStringLiteral("Statistics"), tray::ActionShowTraffic }, // COMPAT: v3.20.1
        { actionShowTrafficGraph, tray::ActionShowTrafficGraph },
        { actionShowActivity, tray::ActionShowActivity },
        { actionSwitchFilterEnabled, tray::ActionSwitchFilterEnabled },
        { actionSwitchSnoozeAlerts, tray::ActionSwitchSnoozeAlerts },
        { actionShowBlockTrafficMenu, tray::ActionShowBlockTrafficMenu },
        { actionShowFilterModeMenu, tray::ActionShowFilterModeMenu },
        { actionShowTrayMenu, tray::ActionShowTrayMenu }, { actionIgnore, tray::ActionIgnore }
    };

    return name.isEmpty() ? tray::ActionNone : actionTypeNamesMap.value(name, tray::ActionNone);
}

tray::ActionType defaultActionTypeByClick(tray::ClickType clickType)
{
    switch (clickType) {
    case tray::SingleClick:
        return tray::ActionShowProgramsOrAlert;
    case tray::CtrlSingleClick:
        return tray::ActionShowOptions;
    case tray::AltSingleClick:
        return tray::ActionIgnore;
    case tray::DoubleClick:
        return tray::ActionIgnore;
    case tray::MiddleClick:
        return tray::ActionShowTraffic;
    case tray::RightClick:
        return tray::ActionShowTrayMenu;
    default:
        return tray::ActionNone;
    }
}

tray::ClickType clickTypeByMouse(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    switch (button) {
    case Qt::LeftButton: {
        if (modifiers & Qt::ControlModifier) {
            return tray::CtrlSingleClick;
        } else if (modifiers & Qt::AltModifier) {
            return tray::AltSingleClick;
        }
    } break;
    case Qt::MiddleButton: {
        return tray::MiddleClick;
    } break;
    case Qt::RightButton: {
        return tray::RightClick;
    } break;
    }

    return tray::SingleClick;
}

void setActionCheckable(QAction *action, bool checked = false, const QObject *receiver = nullptr,
        const char *member = nullptr)
{
    action->setCheckable(true);
    action->setChecked(checked);

    if (receiver) {
        QObject::connect(action, SIGNAL(toggled(bool)), receiver, member);
    }
}

struct AddActionArgs
{
    const QString &iconPath;
    const QObject *receiver = nullptr;
    const char *member = nullptr;
    QVariant userData;
    bool checkable = false;
    bool checked = false;
};

QAction *addAction(QWidget *widget, const AddActionArgs &a)
{
    auto action = new QAction(widget);

    if (a.userData.isValid()) {
        action->setData(a.userData);
    }

    if (!a.iconPath.isEmpty()) {
        action->setIcon(IconCache::icon(a.iconPath));
    }
    if (a.receiver) {
        QObject::connect(action, SIGNAL(triggered(bool)), a.receiver, a.member);
    }
    if (a.checkable) {
        setActionCheckable(action, a.checked);
    }

    widget->addAction(action);

    return action;
}

void setFlagAction(QAction *action, int id, bool checked, const QString &text)
{
    action->setText(text);
    action->setData(id);
    action->setChecked(checked);
}

void updateActionsVisible(const QList<QAction *> &actions, int visibleCount)
{
    int index = 0;
    for (QAction *action : actions) {
        action->setVisible(index++ < visibleCount);
    }
}

void updateActionsEnabled(const QList<QAction *> &actions, bool editEnabled)
{
    for (QAction *action : actions) {
        action->setEnabled(editEnabled && action->isVisible());
    }
}

int selectedActionIndex(QMenu *menu)
{
    return menu->actions().indexOf(menu->defaultAction());
}

void updateMenuToolTip(QMenu *menu)
{
    const auto a = menu->defaultAction();
    if (!a)
        return;

    menu->menuAction()->setToolTip(a->toolTip());
}

void selectMenuAction(QMenu *menu, const QStringList &iconPaths, int index)
{
    menu->setDefaultAction(menu->actions().at(index));

    menu->setIcon(IconCache::icon(iconPaths.at(index)));

    // The Main window's tool bar shows it on the menu's button
    updateMenuToolTip(menu);
}

bool checkAlertFilterMode(const FirewallConf &conf, const IniUser &iniUser)
{
    switch (conf.filterMode()) {
    case FirewallConf::ModeAutoLearn:
        return iniUser.progAlertWindowAutoLearn();
    case FirewallConf::ModeAskToConnect:
        return true;
    case FirewallConf::ModeBlockAll:
        return iniUser.progAlertWindowBlockAll();
    case FirewallConf::ModeAllowAll:
        return iniUser.progAlertWindowAllowAll();
    default:
        return false;
    }
}

}

TrayIcon::TrayIcon(QObject *parent) : QSystemTrayIcon(parent), m_ctrl(new TrayController(this))
{
    setupUi();
    setupController();

    connect(this, &QSystemTrayIcon::activated, this, &TrayIcon::onTrayActivated);

    connect(this, &QSystemTrayIcon::messageClicked, this, &TrayIcon::onTrayMessageClicked,
            Qt::QueuedConnection);

    connect(confManager(), &ConfManager::confChanged, this, &TrayIcon::updateTrayMenu);
    connect(confManager(), &ConfManager::iniUserChanged, this, &TrayIcon::updateTrayMenu);

    connect(confAppManager(), &ConfAppManager::appAlerted, this, &TrayIcon::onAppAlerted,
            Qt::QueuedConnection);
    connect(pendingConnManager(), &PendingConnManager::connChanged, this,
            &TrayIcon::onPendingConnChanged, Qt::QueuedConnection);

    connect(groupListModel(), &GroupListModel::modelReset, this, &TrayIcon::updateGroupFlagActions,
            Qt::QueuedConnection);
    connect(groupListModel(), &GroupListModel::dataChanged, this, &TrayIcon::updateGroupFlagActions,
            Qt::QueuedConnection);

    connect(confRuleManager(), &ConfRuleManager::ruleUpdated, this, &TrayIcon::updateRuleActions,
            Qt::QueuedConnection);
    connect(confRuleManager(), &ConfRuleManager::trayMenuUpdated, this,
            &TrayIcon::updateRuleActions, Qt::QueuedConnection);

    connect(windowManager(), &WindowManager::graphWindowVisibilityChanged, this,
            &TrayIcon::updateGraphActions);

    connect(driverManager(), &DriverManager::isDeviceOpenedChanged, this,
            &TrayIcon::updateTrayIconShape);
}

void TrayIcon::setIconPath(const QString &v)
{
    if (m_iconPath != v) {
        m_iconPath = v;
        emit iconPathChanged(v);
    }
}

void TrayIcon::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (WindowManager::activateModalWidget())
        return;

    switch (reason) {
    case QSystemTrayIcon::Trigger: {
        onTrayActivatedByTrigger();
    } break;
    case QSystemTrayIcon::DoubleClick: {
        onTrayActivatedByClick(tray::DoubleClick);
    } break;
    case QSystemTrayIcon::MiddleClick: {
        onTrayActivatedByClick(tray::MiddleClick);
    } break;
    case QSystemTrayIcon::Context: {
        onTrayActivatedByClick(tray::RightClick);
    } break;
    default:
        break;
    }
}

void TrayIcon::onTrayMessageClicked()
{
    auto windowManager = Fort::windowManager();

    switch (m_lastTrayMessageType) {
    case tray::MessageNewVersion: {
        windowManager->showUpdatesWindow();
    } break;
    case tray::MessageZones: {
        windowManager->showZonesWindow();
    } break;
    case tray::MessageAlert: {
        windowManager->showProgramAlertWindow();
    } break;
    default:
        windowManager->showOptionsWindow();
    }
}

void TrayIcon::onAppAlerted(bool alerted)
{
    updateTrayIcon(alerted);

    if (alerted) {
        sendAlertMessage();
    }
}

void TrayIcon::onPendingConnChanged()
{
    if (iniUser().progSnoozeAlerts())
        return;

    // The new pending connections are decided in the Alert Program window
    const qint64 lastConnId = pendingConnManager()->lastConnId();
    const bool isNewConn = (lastConnId > m_lastPendingConnId);

    m_lastPendingConnId = lastConnId;

    if (isNewConn) {
        windowManager()->showProgramAlertWindow(/*activate=*/false);
    }
}

void TrayIcon::updateTrayIcon(bool alerted)
{
    if (m_alerted == alerted)
        return;

    m_alerted = alerted;
    m_animatedAlert = false;

    if (m_alerted && !iniUser().trayShowAlert())
        return;

    updateAlertTimer();
    updateTrayIconShape();
}

void TrayIcon::showTrayMessage(const QString &message, tray::MessageType type)
{
    m_lastTrayMessageType = type;

    showMessage(QGuiApplication::applicationDisplayName(), message);
}

void TrayIcon::showTrayMenu(const QPoint &pos)
{
    m_menu->popup(pos);
}

void TrayIcon::hideTrayMenuLater()
{
    QMetaObject::invokeMethod(m_menu, &QMenu::hide, Qt::QueuedConnection);
}

void TrayIcon::updateTrayMenu(bool onlyFlags)
{
    if (!onlyFlags) {
        updateGroupFlagActions();
        updateRuleActions();
        updateGraphActions();
    }

    updateTrayMenuFlags();
    updateTrayIconShape();
    updateClickActions();
    updateActionHotKeys();
    updateHotKeys();
}

void TrayIcon::setupController()
{
    connect(windowManager(), &WindowManager::windowVisibilityChanged, this,
            &TrayIcon::onWindowVisibilityChanged);

    connect(settings(), &FortSettings::passwordCheckedChanged, this,
            &TrayIcon::updateTrayMenuFlags);

    connect(ctrl(), &TrayController::retranslateUi, this, &TrayIcon::retranslateUi);

    retranslateUi();
}

void TrayIcon::retranslateUi()
{
    m_mainAction->setText(tr("My Fort"));
    m_programsAction->setText(tr("Programs"));
    m_optionsMenu->setTitle(tr("Options"));
    m_optionsAction->setText(tr("Options"));
    m_rulesAction->setText(tr("Rules"));
    m_zonesAction->setText(tr("Zones"));
    m_groupsAction->setText(tr("Groups"));
    m_speedLimitsAction->setText(tr("Speed Limits"));
    m_timePeriodsAction->setText(tr("Time Periods"));
    m_servicesAction->setText(tr("Services"));
    m_statisticsMenu->setTitle(tr("Statistics"));
    m_trafficAction->setText(tr("Traffic"));
    m_activityAction->setText(tr("Activity"));
    m_connectionsAction->setText(tr("Connections"));
    m_filterSimAction->setText(tr("Filter Simulator"));
    m_graphsMenu->setTitle(tr("Graphs"));
    m_graphAction->setText(tr("Traffic Graph"));
    m_graphsAction->setText(tr("Graphs"));

    m_filterEnabledAction->setText(tr("Filter Enabled"));
    m_snoozeAlertsAction->setText(tr("Snooze Alerts"));

    m_blockTrafficMenu->setTitle(tr("Block Traffic"));
    ControlUtil::setActionTexts(m_blockTrafficMenu->actions(), FirewallConf::blockTrafficNames());
    updateMenuToolTip(m_blockTrafficMenu);

    m_filterModeMenu->setTitle(tr("Filter Mode"));
    ControlUtil::setActionTexts(m_filterModeMenu->actions(), FirewallConf::filterModeNames());
    updateMenuToolTip(m_filterModeMenu);

    m_quitAction->setText(tr("Quit"));
}

void TrayIcon::setupUi()
{
    setupTrayMenu();
    updateTrayMenu();

    this->setContextMenu(m_menu);
    this->setToolTip(QApplication::applicationDisplayName());
}

void TrayIcon::setupTrayMenu()
{
    m_menu = new ClickableMenu(windowManager()->nativeWindow());

    connect(m_menu, &QMenu::aboutToShow, this, [&] {
        if (WindowManager::activateModalWidget()) {
            hideTrayMenuLater();
        }
    });

    setupTrayMenuTopActions();

    m_menu->addSeparator();
    m_groupFlagActions = addFlagActions(MAX_GROUP_FLAG_ACTIONS_COUNT,
            SLOT(switchTrayGroupFlag(bool)), HotKey::appGroupModifier);

    m_menu->addSeparator();
    m_ruleActions = addFlagActions(
            MAX_RULE_ACTIONS_COUNT, SLOT(switchTrayRuleFlag(bool)), HotKey::ruleModifier);

    m_menu->addSeparator();
    setupTrayMenuBottomActions();
}

void TrayIcon::setupTrayMenuTopActions()
{
    m_mainAction =
            addAction(m_menu, { ":/icons/fort.png", this, SLOT(onShowWindowAction()), WindowMain });
    m_mainAction->setObjectName("mainAction");
    addHotKey(m_mainAction, HotKey::main);

    m_programsAction = addAction(m_menu,
            { ":/icons/application.png", this, SLOT(onShowWindowAction()), WindowPrograms });
    m_programsAction->setObjectName("programsAction");
    addHotKey(m_programsAction, HotKey::programs);

    m_programsOrAlertAction =
            addAction(m_menu, { QString(), this, SLOT(showProgramsOrAlertWindow()) });
    m_programsOrAlertAction->setObjectName("programsOrAlertAction");
    m_programsOrAlertAction->setVisible(false);

    setupTrayMenuOptions();
    m_menu->addMenu(m_optionsMenu);

    setupTrayMenuStatistics();
    m_menu->addMenu(m_statisticsMenu);

    setupTrayMenuGraphs();
    m_menu->addMenu(m_graphsMenu);

    m_menu->addSeparator();

    m_filterEnabledAction = addAction(m_menu,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchFilterEnabled,
                    /*checkable=*/true });
    m_filterEnabledAction->setObjectName("filterEnabledAction");
    addHotKey(m_filterEnabledAction, HotKey::filter);

    m_snoozeAlertsAction = addAction(m_menu,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchSnoozeAlerts,
                    /*checkable=*/true });
    m_snoozeAlertsAction->setObjectName("snoozeAlertsAction");
    m_snoozeAlertsAction->setIcon(
            ControlUtil::checkableIcon(":/icons/do_disturb.png", ":/icons/do_not_disturb.png"));
    addHotKey(m_snoozeAlertsAction, HotKey::snoozeAlerts);

    m_blockTrafficMenu = addSelectMenu(blockTrafficIniKeys, FirewallConf::blockTrafficIconPaths());
    m_blockTrafficMenuAction =
            addMenuPopupAction(m_blockTrafficMenu, tray::ActionShowBlockTrafficMenu);
    m_blockTrafficMenuAction->setObjectName("blockTrafficMenuAction");

    m_filterModeMenu = addSelectMenu(filterModeIniKeys, FirewallConf::filterModeIconPaths());
    m_filterModeMenuAction = addMenuPopupAction(m_filterModeMenu, tray::ActionShowFilterModeMenu);
    m_filterModeMenuAction->setObjectName("filterModeMenuAction");
}

void TrayIcon::setupTrayMenuOptions()
{
    m_optionsMenu = new QMenu(m_menu);
    m_optionsMenu->setIcon(IconCache::icon(":/icons/cog.png"));

    m_optionsAction = addAction(
            m_optionsMenu, { ":/icons/cog.png", this, SLOT(onShowWindowAction()), WindowOptions });
    m_optionsAction->setObjectName("optionsAction");
    addHotKey(m_optionsAction, HotKey::options);

    m_rulesAction = addAction(
            m_optionsMenu, { ":/icons/script.png", this, SLOT(onShowWindowAction()), WindowRules });
    m_rulesAction->setObjectName("rulesAction");
    addHotKey(m_rulesAction, HotKey::rules);

    m_zonesAction = addAction(m_optionsMenu,
            { ":/icons/ip_class.png", this, SLOT(onShowWindowAction()), WindowZones });
    m_zonesAction->setObjectName("zonesAction");
    addHotKey(m_zonesAction, HotKey::zones);

    m_optionsMenu->addSeparator();

    m_groupsAction = addAction(m_optionsMenu,
            { ":/icons/application_double.png", this, SLOT(onShowWindowAction()), WindowGroups });
    m_groupsAction->setObjectName("groupsAction");
    addHotKey(m_groupsAction, HotKey::groups);

    m_speedLimitsAction = addAction(m_optionsMenu,
            { ":/icons/speedometer.png", this, SLOT(onShowWindowAction()), WindowSpeedLimits });
    m_speedLimitsAction->setObjectName("speedLimitsAction");
    addHotKey(m_speedLimitsAction, HotKey::speedLimits);

    m_timePeriodsAction = addAction(m_optionsMenu,
            { ":/icons/clock.png", this, SLOT(onShowWindowAction()), WindowTimePeriods });
    m_timePeriodsAction->setObjectName("timePeriodsAction");
    addHotKey(m_timePeriodsAction, HotKey::timePeriods);

    m_servicesAction = addAction(m_optionsMenu,
            { ":/icons/windows-48.png", this, SLOT(onShowWindowAction()), WindowServices });
    m_servicesAction->setObjectName("servicesAction");
    addHotKey(m_servicesAction, HotKey::services);

    m_servicesAction->setEnabled(settings()->hasMasterAdmin());
}

void TrayIcon::setupTrayMenuStatistics()
{
    m_statisticsMenu = new QMenu(m_menu);
    m_statisticsMenu->setIcon(IconCache::icon(":/icons/chart_bar.png"));

    m_trafficAction = addAction(m_statisticsMenu,
            { ":/icons/chart_bar.png", this, SLOT(onShowWindowAction()), WindowTraffic });
    m_trafficAction->setObjectName("trafficAction");
    addHotKey(m_trafficAction, HotKey::traffic);

    m_activityAction = addAction(m_statisticsMenu,
            { ":/icons/document_tree.png", this, SLOT(onShowWindowAction()), WindowActivity });
    addHotKey(m_activityAction, HotKey::activity);

    m_connectionsAction = addAction(m_statisticsMenu,
            { ":/icons/connect.png", this, SLOT(onShowWindowAction()), WindowConnections });
    m_connectionsAction->setObjectName("connectionsAction");
    addHotKey(m_connectionsAction, HotKey::connections);

    m_statisticsMenu->addSeparator();

    m_filterSimAction = addAction(m_statisticsMenu,
            { ":/icons/filter.png", this, SLOT(onShowWindowAction()), WindowFilterSim });
    m_filterSimAction->setObjectName("filterSimAction");
    addHotKey(m_filterSimAction, HotKey::filterSim);
}

void TrayIcon::setupTrayMenuGraphs()
{
    m_graphsMenu = new QMenu(m_menu);
    m_graphsMenu->setIcon(IconCache::icon(":/icons/action_log.png"));

    m_graphAction = addAction(m_graphsMenu,
            { QString(), this, SLOT(onShowWindowAction()), WindowGraph, /*checkable=*/true,
                    windowManager()->isWindowOpen(WindowGraph) });
    m_graphAction->setObjectName("graphAction");
    addHotKey(m_graphAction, HotKey::graph);

    m_graphActions = addGraphActions();

    m_graphsMenu->addSeparator();

    m_graphsAction = addAction(m_graphsMenu,
            { ":/icons/action_log.png", this, SLOT(onShowWindowAction()), WindowGraphs });
    m_graphsAction->setObjectName("graphsAction");
}

QMenu *TrayIcon::addSelectMenu(const QList<const char *> &iniKeys, const QStringList &iconPaths)
{
    auto menu = ControlUtil::createMenu(m_menu);

    int index = 0;
    for (const char *iniKey : iniKeys) {
        QAction *a = addAction(menu, { iconPaths.at(index++) });

        addHotKey(a, iniKey);
    }

    connect(menu, &QMenu::triggered, this,
            [this, menu](QAction *action) { selectTrayFlag(menu, action); });

    m_menu->addMenu(menu);

    return menu;
}

QAction *TrayIcon::addMenuPopupAction(QMenu *menu, tray::ActionType actionType)
{
    QAction *a = addAction(
            m_menu, { /*iconPath=*/ {}, /*receiver=*/nullptr, /*member=*/nullptr, actionType });
    a->setVisible(false);

    connect(a, &QAction::triggered, menu, [menu] { menu->popup(QCursor::pos()); });

    return a;
}

QList<QAction *> TrayIcon::addFlagActions(int count, const char *member, const char *modifierIniKey)
{
    QList<QAction *> actions;

    for (int i = 0; i < count; ++i) {
        QAction *a = addAction(
                m_menu, { QString(), this, member, tray::ActionNone, /*checkable=*/true });

        if (i < MAX_FKEY_COUNT) {
            addHotKey(a, modifierIniKey);
        }

        actions.append(a);
    }

    return actions;
}

QList<QAction *> TrayIcon::addGraphActions()
{
    // The extra graphs' actions: the main graph's one is m_graphAction
    QList<QAction *> actions;

    for (int i = 1; i < IniGraph::maxCount; ++i) {
        QAction *a = addAction(m_graphsMenu,
                { QString(), this, SLOT(switchGraphWindow()), /*userData=*/ {},
                        /*checkable=*/true });

        actions.append(a);
    }

    return actions;
}

void TrayIcon::setupTrayMenuBottomActions()
{
    m_quitAction =
            addAction(m_menu, { ":/icons/standby.png", windowManager(), SIGNAL(requestQuit()) });
    m_quitAction->setObjectName("quitAction");
    addHotKey(m_quitAction, HotKey::quit);

    m_trayMenuAction = addMenuPopupAction(m_menu, tray::ActionShowTrayMenu);
    m_trayMenuAction->setObjectName("trayMenuAction");
}

bool TrayIcon::isEditEnabled() const
{
    return !settings()->isPasswordRequired();
}

void TrayIcon::updateTrayMenuFlags()
{
    const bool editEnabled = isEditEnabled();

    m_filterEnabledAction->setEnabled(editEnabled);
    m_filterEnabledAction->setChecked(conf().filterEnabled());

    m_snoozeAlertsAction->setEnabled(editEnabled);
    m_snoozeAlertsAction->setChecked(iniUser().progSnoozeAlerts());

    m_blockTrafficMenu->setEnabled(editEnabled);
    selectMenuAction(
            m_blockTrafficMenu, FirewallConf::blockTrafficIconPaths(), conf().blockTrafficIndex());

    m_filterModeMenu->setEnabled(editEnabled);
    selectMenuAction(m_filterModeMenu, FirewallConf::filterModeIconPaths(), conf().filterMode());

    updateActionsEnabled(m_groupFlagActions, editEnabled);
    updateActionsEnabled(m_ruleActions, editEnabled);
}

void TrayIcon::updateGroupFlagActions()
{
    const auto groupListModel = Fort::groupListModel();

    const int trayMaxGroups = iniUser().trayMaxGroups(MAX_GROUP_FLAG_ACTIONS_COUNT);
    const int groupsCount =
            std::min({ groupListModel->rowCount(), trayMaxGroups, MAX_GROUP_FLAG_ACTIONS_COUNT });

    for (int i = 0; i < groupsCount; ++i) {
        const auto &groupRow = groupListModel->groupRowAt(i);

        setFlagAction(m_groupFlagActions.at(i), groupRow.groupId, groupRow.enabled,
                GroupListModel::menuLabel(groupRow));
    }

    updateActionsVisible(m_groupFlagActions, groupsCount);
    updateActionsEnabled(m_groupFlagActions, isEditEnabled());
}

void TrayIcon::updateRuleActions()
{
    const auto rules = confRuleManager()->getTrayMenuRules();
    const int rulesCount = std::min(int(rules.size()), MAX_RULE_ACTIONS_COUNT);

    for (int i = 0; i < rulesCount; ++i) {
        const auto &rule = rules[i];

        setFlagAction(m_ruleActions.at(i), rule.ruleId, rule.enabled, rule.ruleName);
    }

    updateActionsVisible(m_ruleActions, rulesCount);
    updateActionsEnabled(m_ruleActions, isEditEnabled());
}

void TrayIcon::updateGraphActions()
{
    auto &iniUser = Fort::iniUser();

    // The first id is the main graph's
    const auto graphIds = iniUser.graphWindowIds();
    const int graphsCount = graphIds.size() - 1;

    for (int i = 0; i < graphsCount; ++i) {
        const int graphId = graphIds[i + 1];

        setFlagAction(m_graphActions.at(i), graphId, windowManager()->isGraphWindowShown(graphId),
                IniGraph(iniUser, graphId).name());
    }

    updateActionsVisible(m_graphActions, graphsCount);
}

void TrayIcon::sendAlertMessage()
{
    const auto &iniUser = Fort::iniUser();

    if (!checkAlertFilterMode(conf(), iniUser))
        return;

    if (iniUser.progNotifyMessage()) {
        showTrayMessage(tr("New program(s) request network access"), tray::MessageAlert);
    }

    if (iniUser.progAlertSound()) {
        OsUtil::playSound();
    }

    if (iniUser.progAlertWindowAutoShow() && !iniUser.progSnoozeAlerts()) {
        windowManager()->showProgramAlertWindow(/*activate=*/false);
    }
}

void TrayIcon::updateAlertTimer()
{
    if (!iniUser().trayAnimateAlert()) {
        removeAlertTimer();
        return;
    }

    setupAlertTimer();

    m_animatedAlert = m_alerted;

    if (m_alerted) {
        m_alertTimer->start();
    } else {
        m_alertTimer->stop();
    }
}

void TrayIcon::setupAlertTimer()
{
    if (m_alertTimer)
        return;

    m_alertTimer = new QTimer(this);
    m_alertTimer->setInterval(1000);

    connect(m_alertTimer, &QTimer::timeout, this, [&] {
        m_animatedAlert = !m_animatedAlert;
        updateTrayIconShape();
    });
}

void TrayIcon::removeAlertTimer()
{
    if (!m_alertTimer)
        return;

    delete m_alertTimer;
    m_alertTimer = nullptr;
}

void TrayIcon::updateTrayIconShape()
{
    m_driverFiltering = conf().filterEnabled() && driverManager()->isDeviceOpened();

    bool isDefault = false;
    setIconPath(trayIconPath(isDefault));

    const QIcon icon = getTrayIcon();

    this->setIcon(icon);

    windowManager()->taskbarButton().setApplicationBadge(isDefault ? QIcon() : icon);
}

QIcon TrayIcon::getTrayIcon() const
{
    if (!m_driverFiltering) {
        return GuiUtil::overlayIcon(iconPath(), ":/icons/cancel.png");
    }

    if (m_alerted) {
        const QString alertIconPath = ":/icons/error.png";

        return m_animatedAlert ? IconCache::icon(alertIconPath)
                               : GuiUtil::overlayIcon(iconPath(), alertIconPath);
    }

    return IconCache::icon(iconPath());
}

QString TrayIcon::trayIconPath(bool &isDefault) const
{
    if (!m_driverFiltering) {
        return ":/icons/fort_gray.png";
    }

    return trayIconBlockPath(conf().blockTrafficIndex(), isDefault);
}

QString TrayIcon::trayIconBlockPath(int blockType, bool &isDefault) const
{
    switch (blockType) {
    case FirewallConf::BlockTrafficAll:
        return ":/icons/fort_deny.png";
    case FirewallConf::BlockTrafficInetLan:
        return ":/icons/fort_red.png";
    case FirewallConf::BlockTrafficInet:
    case FirewallConf::BlockTrafficLan:
        return ":/icons/fort_orange.png";
    default:
        isDefault = true;
        return ":/icons/fort.png";
    }
}

void TrayIcon::saveTrayFlags()
{
    conf().setFilterEnabled(m_filterEnabledAction->isChecked());
    iniUser().setProgSnoozeAlerts(m_snoozeAlertsAction->isChecked());

    conf().setBlockTrafficIndex(selectedActionIndex(m_blockTrafficMenu));
    conf().setFilterMode(FirewallConf::FilterMode(selectedActionIndex(m_filterModeMenu)));

    confManager()->saveFlags();

    updateTrayMenuFlags();
}

void TrayIcon::onShowWindowAction()
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    const auto windowCode = WindowCode(action->data().toInt());

    constexpr int alwaysSwitchWindows = WindowGraph;

    if ((windowCode & alwaysSwitchWindows) != 0 || iniUser().traySwitchWindow()) {
        windowManager()->switchWindowByCode(windowCode);
    } else {
        windowManager()->showWindowByCode(windowCode);
    }
}

void TrayIcon::switchGraphWindow()
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    const int graphId = action->data().toInt();

    windowManager()->switchGraphWindow(graphId);
}

void TrayIcon::switchTrayFlag(bool /*checked*/)
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    confirmSaveTrayFlags(tr("Are you sure to switch the \"%1\"?").arg(action->text()));
}

void TrayIcon::selectTrayFlag(QMenu *menu, QAction *action)
{
    if (action == menu->defaultAction())
        return;

    menu->setDefaultAction(action);

    confirmSaveTrayFlags(tr("Are you sure to select the \"%1\"?").arg(action->text()));
}

void TrayIcon::confirmSaveTrayFlags(const QString &question)
{
    if (!iniUser().confirmTrayFlags()) {
        saveTrayFlags();
        return;
    }

    windowManager()->showQuestionBox(
            this,
            [this](bool confirmed) {
                if (confirmed) {
                    saveTrayFlags();
                } else {
                    updateTrayMenuFlags();
                }
            },
            question);
}

void TrayIcon::switchTrayGroupFlag(bool checked)
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    const quint8 groupId = action->data().toUInt();

    confGroupManager()->updateGroupEnabled(groupId, checked);
}

void TrayIcon::switchTrayRuleFlag(bool checked)
{
    const auto action = qobject_cast<QAction *>(sender());

    const quint16 ruleId = action->data().toUInt();

    confRuleManager()->updateRuleEnabled(ruleId, checked);
}

void TrayIcon::updateActionHotKeys()
{
    // An action's shortcut works in the app's windows without the registered hot key
    const bool enabled = iniUser().hotKeyEnabled();

    int groupIndex = 0;
    int ruleIndex = 0;
    int index = 0;
    for (auto action : hotKeyManager()->actions()) {
        const auto &iniKey = m_actionIniKeys[index];

        const QString shortcutText = enabled ? iniUser().hotKeyValue(iniKey) : QString();
        QKeySequence shortcut = QKeySequence::fromString(shortcutText);

        if (!shortcut.isEmpty() && iniKey == HotKey::appGroupModifier) {
            const QKeyCombination key = shortcut[0];

            shortcut = key.keyboardModifiers() | (Qt::Key_F1 + groupIndex);
            ++groupIndex;
        }

        if (!shortcut.isEmpty() && iniKey == HotKey::ruleModifier) {
            const QKeyCombination key = shortcut[0];

            shortcut = key.keyboardModifiers() | (Qt::Key_F1 + ruleIndex);
            ++ruleIndex;
        }

        action->setShortcut(shortcut);

        ++index;
    }
}

void TrayIcon::addHotKey(QAction *action, const char *iniKey)
{
    hotKeyManager()->addAction(action);

    m_actionIniKeys.append(iniKey);
}

void TrayIcon::updateHotKeys()
{
    hotKeyManager()->initialize(iniUser().hotKeyGlobal());
}

tray::ActionType TrayIcon::clickEventActionType(IniUser &iniUser, tray::ClickType clickType)
{
    const QString eventName = clickNameByType(clickType);
    const QString actionName = iniUser.trayAction(eventName);

    const auto actionType = actionTypeByName(actionName);
    return (actionType != tray::ActionNone) ? actionType : defaultActionTypeByClick(clickType);
}

void TrayIcon::setClickEventActionType(
        IniUser &iniUser, tray::ClickType clickType, tray::ActionType actionType)
{
    const QString eventName = clickNameByType(clickType);
    const QString actionName = actionNameByType(actionType);

    iniUser.setTrayAction(eventName, actionName);
}

void TrayIcon::resetClickEventActionType(IniUser &iniUser, tray::ClickType clickType)
{
    const tray::ActionType actionType = defaultActionTypeByClick(clickType);

    setClickEventActionType(iniUser, clickType, actionType);
}

void TrayIcon::updateClickActions()
{
    for (int i = 0; i < tray::ClickTypeCount; ++i) {
        m_clickActions[i] = clickActionFromIni(tray::ClickType(i));
    }
}

QAction *TrayIcon::clickAction(tray::ClickType clickType) const
{
    return m_clickActions[clickType];
}

QAction *TrayIcon::clickActionFromIni(tray::ClickType clickType) const
{
    const tray::ActionType actionType = clickEventActionType(iniUser(), clickType);

    return clickActionByType(actionType);
}

QAction *TrayIcon::clickActionByType(tray::ActionType actionType) const
{
    QAction *const actions[] = {
        m_mainAction,
        m_programsAction,
        m_programsOrAlertAction,
        m_optionsAction,
        m_trafficAction,
        m_connectionsAction,
        m_graphAction,
        m_activityAction,
        m_filterEnabledAction,
        m_snoozeAlertsAction,
        m_blockTrafficMenuAction,
        m_filterModeMenuAction,
        m_trayMenuAction,
    };

    if (actionType > tray::ActionNone && actionType < tray::ActionIgnore) {
        return actions[actionType];
    }

    return nullptr;
}

void TrayIcon::processMouseClick(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    const auto clickType = clickTypeByMouse(button, modifiers);

    onMouseClicked(clickType, /*menuClickType=*/tray::SingleClick);
}

void TrayIcon::onMouseClicked(tray::ClickType clickType, tray::ClickType menuClickType)
{
    QAction *action = clickAction(clickType);

    if (action) {
        if (clickType == menuClickType && action->data().toInt() == tray::ActionShowTrayMenu) {
            return; // already handled by context-menu logic
        }

        QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection);
    }

    if (clickType == menuClickType) {
        // revert the default action: close context-menu
        hideTrayMenuLater();
    }
}

void TrayIcon::onTrayActivatedByTrigger()
{
    const Qt::KeyboardModifiers modifiers = QApplication::queryKeyboardModifiers();
    const tray::ClickType clickType = (modifiers & Qt::ControlModifier) != 0
            ? tray::CtrlSingleClick
            : ((modifiers & Qt::AltModifier) != 0 ? tray::AltSingleClick : tray::SingleClick);

    if (clickAction(tray::DoubleClick)) {
        m_trayTriggered = true;
        QTimer::singleShot(QApplication::doubleClickInterval(), this, [=, this] {
            if (m_trayTriggered) {
                onTrayActivatedByClick(clickType);
            }
        });
    } else {
        onTrayActivatedByClick(clickType);
    }
}

void TrayIcon::onTrayActivatedByClick(tray::ClickType clickType)
{
    m_trayTriggered = false;

    onMouseClicked(clickType);
}

void TrayIcon::showProgramsOrAlertWindow()
{
    if (m_alerted) {
        windowManager()->showProgramAlertWindow();
    } else {
        m_programsAction->trigger();
    }
}

void TrayIcon::onWindowVisibilityChanged(WindowCode code, bool isVisible)
{
    switch (code) {
    case WindowPrograms:
    case WindowProgramAlert: {
        updateTrayIcon(/*alerted=*/false);
    } break;
    case WindowGraph: {
        m_graphAction->setChecked(isVisible);
    } break;
    }
}
