#include "trayicon.h"

#include <QApplication>
#include <QMenu>
#include <QScreen>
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
#include <form/controls/tooltipwidget.h>
#include <form/form_types.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/hotkeymanager.h>
#include <manager/windowmanager.h>
#include <model/grouplistmodel.h>
#include <stat/pendingconnmanager.h>
#include <theme/iniicon.h>
#include <user/inigraph.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/osutil.h>
#include <util/window/widgetwindow.h>

#include "traycontroller.h"
#include "traystatuswindow.h"

using namespace Fort;

namespace {

inline constexpr QUuid trayIconBaseGuid(
        0x5a94ef15, 0x3c96, 0x4938, 0xad, 0xc6, 0x85, 0x81, 0x96, 0x96, 0xf4, 0xc6);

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

struct TrayIconInfo
{
    const char *iniKey;
    const char *iconPath;
};

// Indexed by FirewallConf::BlockTrafficType, the last one is for the disabled filtering
inline constexpr TrayIconInfo trayIconInfos[] = {
    { "tray/normal", ":/icons/fort.png" },
    { "tray/block_inet", ":/icons/fort_orange.png" },
    { "tray/block_lan", ":/icons/fort_orange.png" },
    { "tray/block_inet_lan", ":/icons/fort_red.png" },
    { "tray/block_all", ":/icons/fort_deny.png" },
    { "tray/disabled", ":/icons/fort_gray.png" },
};

inline constexpr int trayIconDisabledIndex = int(std::size(trayIconInfos)) - 1;

static_assert(FirewallConf::BlockTrafficAll + 1 == trayIconDisabledIndex);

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

// Above the point, else below it, inside the screen, as a native menu: Qt moves a menu down to the
// screen's bottom, over the taskbar, when the point isn't at the cursor
QPoint menuPopupPos(QMenu *menu, const QPoint &pos)
{
    const QScreen *screen = QGuiApplication::screenAt(pos);
    if (!screen)
        return pos;

    const QRect screenRect = screen->geometry();
    const QSize size = menu->sizeHint();

    QRect rect(QPoint(pos.x(), pos.y() - size.height()), size);
    if (rect.top() < screenRect.top()) {
        rect.moveTop(pos.y() + 1);
    }

    return ToolTipWidget::boundedRect(rect, screenRect).topLeft();
}

void popupMenu(QMenu *menu, const QPoint &pos)
{
    menu->popup(menuPopupPos(menu, pos));

    // Activated to get the keyboard and to close on a click outside while the app is inactive
    menu->activateWindow();
}

}

TrayIcon::TrayIcon(QObject *parent) :
    NotifyIcon(trayIconBaseGuid, parent), m_ctrl(new TrayController(this))
{
    setupUi();
    setupController();

    connect(this, &NotifyIcon::activated, this, &TrayIcon::onTrayActivated);

    connect(this, &NotifyIcon::messageClicked, this, &TrayIcon::onTrayMessageClicked,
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

void TrayIcon::setStateIconPath(const QString &v)
{
    if (m_stateIconPath != v) {
        m_stateIconPath = v;
        emit stateIconPathChanged(v);
    }
}

void TrayIcon::onTrayActivated(NotifyIcon::ActivationReason reason, const QPoint &pos)
{
    if (WindowManager::activateModalWidget())
        return;

    m_menuPos = pos;

    switch (reason) {
    case NotifyIcon::Trigger: {
        onTrayActivatedByTrigger();
    } break;
    case NotifyIcon::DoubleClick: {
        onTrayActivatedByClick(tray::DoubleClick);
    } break;
    case NotifyIcon::MiddleClick: {
        onTrayActivatedByClick(tray::MiddleClick);
    } break;
    case NotifyIcon::Context: {
        onTrayActivatedByClick(tray::RightClick);
    } break;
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
    popupMenu(m_menu, pos);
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
    m_proxiesAction->setText(tr("Proxies"));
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

    ControlUtil::setSelectMenuTexts(
            m_blockTrafficMenu, tr("Block Traffic"), FirewallConf::blockTrafficNames());
    ControlUtil::setSelectMenuTexts(
            m_filterModeMenu, tr("Filter Mode"), FirewallConf::filterModeNames());

    m_quitAction->setText(tr("Quit"));
}

void TrayIcon::setupUi()
{
    setupTrayMenu();
    updateTrayMenu();

    this->setToolTip(QApplication::applicationDisplayName());

    new TrayStatusWindow(this, windowManager()->nativeWindow());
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
    m_snoozeAlertsAction->setIcon(ControlUtil::checkableIcon(
            snoozeAlertsIconPath(/*snoozed=*/false), snoozeAlertsIconPath(/*snoozed=*/true)));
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

    m_proxiesAction = addAction(m_optionsMenu,
            { ":/icons/link.png", this, SLOT(onShowWindowAction()), WindowProxies });
    m_proxiesAction->setObjectName("proxiesAction");
    addHotKey(m_proxiesAction, HotKey::proxies);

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

    connect(a, &QAction::triggered, menu, [this, menu] { popupMenu(menu, m_menuPos); });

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
    ControlUtil::selectMenuAction(m_blockTrafficMenu, conf().blockTrafficIndex());

    m_filterModeMenu->setEnabled(editEnabled);
    ControlUtil::selectMenuAction(m_filterModeMenu, conf().filterMode());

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

    const int iconIndex = m_driverFiltering ? conf().blockTrafficIndex() : trayIconDisabledIndex;
    const TrayIconInfo &iconInfo = trayIconInfos[iconIndex];

    setStateIconPath(iconInfo.iconPath);

    m_trayIconPath = iniIcon().iconPath(iconInfo.iniKey, iconInfo.iconPath);

    const QIcon icon = getTrayIcon();

    this->setIcon(icon);

    const bool isDefault = (iconIndex == FirewallConf::BlockTrafficNone);

    windowManager()->taskbarButton().setApplicationBadge(isDefault ? QIcon() : icon);
}

QIcon TrayIcon::getTrayIcon() const
{
    if (!m_driverFiltering && iniUser().trayShowDisabled()) {
        return GuiUtil::overlayIcon(m_trayIconPath, ":/icons/cancel.png");
    }

    if (m_alerted) {
        const QString alertIconPath = ":/icons/error.png";

        return m_animatedAlert ? IconCache::icon(alertIconPath)
                               : GuiUtil::overlayIcon(m_trayIconPath, alertIconPath);
    }

    return IconCache::icon(m_trayIconPath);
}

void TrayIcon::saveTrayFlags()
{
    conf().setFilterEnabled(m_filterEnabledAction->isChecked());
    iniUser().setProgSnoozeAlerts(m_snoozeAlertsAction->isChecked());

    conf().setBlockTrafficIndex(ControlUtil::selectedActionIndex(m_blockTrafficMenu));
    conf().setFilterMode(
            FirewallConf::FilterMode(ControlUtil::selectedActionIndex(m_filterModeMenu)));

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

QString TrayIcon::snoozeAlertsIconPath(bool snoozed)
{
    return snoozed ? ":/icons/do_not_disturb.png" : ":/icons/do_disturb.png";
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

    m_menuPos = QCursor::pos();

    onMouseClicked(clickType, /*menuShown=*/(clickType == tray::SingleClick));
}

void TrayIcon::onMouseClicked(tray::ClickType clickType, bool menuShown)
{
    QAction *action = clickAction(clickType);

    if (action) {
        if (menuShown && action->data().toInt() == tray::ActionShowTrayMenu) {
            return; // already shown
        }

        QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection);
    }

    if (menuShown) {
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
