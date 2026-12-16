#include "traymenu.h"

#include <QGuiApplication>
#include <QScreen>

#include <algorithm>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confrulemanager.h>
#include <conf/firewallconf.h>
#include <form/controls/controlutil.h>
#include <form/controls/tooltipwidget.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/hotkeymanager.h>
#include <manager/windowmanager.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <user/inigraph.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/iconutil.h>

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

QAction *addMenuAction(QMenu *menu, const AddActionArgs &a)
{
    auto action = new QAction(menu);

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

    menu->addAction(action);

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

void selectProxyMenuAction(QMenu *menu, int proxyId)
{
    const auto actions = menu->actions();

    QAction *offAction = actions.constFirst();
    QAction *proxyAction = ControlUtil::menuActionByData(menu, proxyId);
    if (!proxyAction) {
        proxyAction = offAction;
    }

    const QIcon proxyIcon = IconCache::icon(":/icons/link.png");

    for (QAction *a : actions) {
        a->setIcon((a == proxyAction && a != offAction) ? proxyIcon : QIcon());
    }

    ControlUtil::selectMenuAction(menu, proxyAction);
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

TrayMenu::TrayMenu(QWidget *parent) : ClickableMenu(parent)
{
    setupUi();
    updateMenu();
    retranslateUi();

    setupConnections();
}

QAction *TrayMenu::actionByType(tray::ActionType actionType) const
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

QString TrayMenu::snoozeAlertsIconPath(bool snoozed)
{
    return snoozed ? ":/icons/do_not_disturb.png" : ":/icons/do_disturb.png";
}

void TrayMenu::retranslateUi()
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

    retranslateProxyMenu();

    m_quitAction->setText(tr("Quit"));
}

void TrayMenu::popupAt(const QPoint &pos)
{
    popupMenu(this, pos);
}

void TrayMenu::hideLater()
{
    QMetaObject::invokeMethod(this, &QMenu::hide, Qt::QueuedConnection);
}

void TrayMenu::updateMenu(bool onlyFlags)
{
    if (!onlyFlags) {
        updateGroupFlagActions();
        updateRuleActions();
        updateProxyActions();
        updateGraphActions();
    }

    updateMenuFlags();
    updateActionHotKeys();
    updateHotKeys();
}

void TrayMenu::setupConnections()
{
    connect(confManager(), &ConfManager::confChanged, this, &TrayMenu::updateMenu);
    connect(confManager(), &ConfManager::iniUserChanged, this, &TrayMenu::updateMenu);

    connect(settings(), &FortSettings::passwordCheckedChanged, this, &TrayMenu::updateMenuFlags);

    // Skip the hosts' status updates
    Fort::proxyListModel()->connectColumnChanged(int(ProxyListColumn::Name), this, [this] {
        updateProxyActions();
        updateMenuFlags();
    });

    connect(groupListModel(), &GroupListModel::modelReset, this, &TrayMenu::updateGroupFlagActions,
            Qt::QueuedConnection);
    connect(groupListModel(), &GroupListModel::dataChanged, this, &TrayMenu::updateGroupFlagActions,
            Qt::QueuedConnection);

    connect(confRuleManager(), &ConfRuleManager::ruleUpdated, this, &TrayMenu::updateRuleActions,
            Qt::QueuedConnection);
    connect(confRuleManager(), &ConfRuleManager::trayMenuUpdated, this,
            &TrayMenu::updateRuleActions, Qt::QueuedConnection);

    connect(windowManager(), &WindowManager::windowVisibilityChanged, this,
            &TrayMenu::onWindowVisibilityChanged);
    connect(windowManager(), &WindowManager::graphWindowVisibilityChanged, this,
            &TrayMenu::updateGraphActions);
}

void TrayMenu::retranslateProxyMenu()
{
    m_proxyMenu->setTitle(tr("Default Proxy"));
    m_proxyMenu->actions().constFirst()->setText(tr("Off"));
}

void TrayMenu::setupUi()
{
    connect(this, &QMenu::aboutToShow, this, [&] {
        if (WindowManager::activateModalWidget()) {
            hideLater();
        }
    });

    setupTopActions();

    addSeparator();
    m_groupFlagActions = addFlagActions(MAX_GROUP_FLAG_ACTIONS_COUNT,
            SLOT(switchTrayGroupFlag(bool)), HotKey::appGroupModifier);

    addSeparator();
    m_ruleActions = addFlagActions(
            MAX_RULE_ACTIONS_COUNT, SLOT(switchTrayRuleFlag(bool)), HotKey::ruleModifier);

    addSeparator();
    setupBottomActions();
}

void TrayMenu::setupTopActions()
{
    m_mainAction = addMenuAction(
            this, { ":/icons/fort.png", this, SLOT(onShowWindowAction()), WindowMain });
    m_mainAction->setObjectName("mainAction");
    addHotKey(m_mainAction, HotKey::main);

    m_programsAction = addMenuAction(
            this, { ":/icons/application.png", this, SLOT(onShowWindowAction()), WindowPrograms });
    m_programsAction->setObjectName("programsAction");
    addHotKey(m_programsAction, HotKey::programs);

    m_programsOrAlertAction = addMenuAction(this, { QString() });
    m_programsOrAlertAction->setObjectName("programsOrAlertAction");
    m_programsOrAlertAction->setVisible(false);

    setupOptionsMenu();
    addMenu(m_optionsMenu);

    setupStatisticsMenu();
    addMenu(m_statisticsMenu);

    setupGraphsMenu();
    addMenu(m_graphsMenu);

    addSeparator();

    m_filterEnabledAction = addMenuAction(this,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchFilterEnabled,
                    /*checkable=*/true });
    m_filterEnabledAction->setObjectName("filterEnabledAction");
    addHotKey(m_filterEnabledAction, HotKey::filter);

    m_snoozeAlertsAction = addMenuAction(this,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchSnoozeAlerts,
                    /*checkable=*/true });
    m_snoozeAlertsAction->setObjectName("snoozeAlertsAction");
    m_snoozeAlertsAction->setIcon(IconUtil::checkableIcon(
            snoozeAlertsIconPath(/*snoozed=*/false), snoozeAlertsIconPath(/*snoozed=*/true)));
    addHotKey(m_snoozeAlertsAction, HotKey::snoozeAlerts);

    m_blockTrafficMenu = addSelectMenu(blockTrafficIniKeys, FirewallConf::blockTrafficIconPaths());
    m_blockTrafficMenuAction =
            addMenuPopupAction(m_blockTrafficMenu, tray::ActionShowBlockTrafficMenu);
    m_blockTrafficMenuAction->setObjectName("blockTrafficMenuAction");

    m_filterModeMenu = addSelectMenu(filterModeIniKeys, FirewallConf::filterModeIconPaths());
    m_filterModeMenuAction = addMenuPopupAction(m_filterModeMenu, tray::ActionShowFilterModeMenu);
    m_filterModeMenuAction->setObjectName("filterModeMenuAction");

    m_proxyMenu = addSelectMenu();
}

void TrayMenu::setupOptionsMenu()
{
    m_optionsMenu = new QMenu(this);
    m_optionsMenu->setIcon(IconCache::icon(":/icons/cog.png"));

    m_optionsAction = addMenuAction(
            m_optionsMenu, { ":/icons/cog.png", this, SLOT(onShowWindowAction()), WindowOptions });
    m_optionsAction->setObjectName("optionsAction");
    addHotKey(m_optionsAction, HotKey::options);

    m_rulesAction = addMenuAction(
            m_optionsMenu, { ":/icons/script.png", this, SLOT(onShowWindowAction()), WindowRules });
    m_rulesAction->setObjectName("rulesAction");
    addHotKey(m_rulesAction, HotKey::rules);

    m_zonesAction = addMenuAction(m_optionsMenu,
            { ":/icons/ip_class.png", this, SLOT(onShowWindowAction()), WindowZones });
    m_zonesAction->setObjectName("zonesAction");
    addHotKey(m_zonesAction, HotKey::zones);

    m_optionsMenu->addSeparator();

    m_groupsAction = addMenuAction(m_optionsMenu,
            { ":/icons/application_double.png", this, SLOT(onShowWindowAction()), WindowGroups });
    m_groupsAction->setObjectName("groupsAction");
    addHotKey(m_groupsAction, HotKey::groups);

    m_speedLimitsAction = addMenuAction(m_optionsMenu,
            { ":/icons/speedometer.png", this, SLOT(onShowWindowAction()), WindowSpeedLimits });
    m_speedLimitsAction->setObjectName("speedLimitsAction");
    addHotKey(m_speedLimitsAction, HotKey::speedLimits);

    m_proxiesAction = addMenuAction(
            m_optionsMenu, { ":/icons/link.png", this, SLOT(onShowWindowAction()), WindowProxies });
    m_proxiesAction->setObjectName("proxiesAction");
    addHotKey(m_proxiesAction, HotKey::proxies);

    m_timePeriodsAction = addMenuAction(m_optionsMenu,
            { ":/icons/clock.png", this, SLOT(onShowWindowAction()), WindowTimePeriods });
    m_timePeriodsAction->setObjectName("timePeriodsAction");
    addHotKey(m_timePeriodsAction, HotKey::timePeriods);

    m_servicesAction = addMenuAction(m_optionsMenu,
            { ":/icons/windows-48.png", this, SLOT(onShowWindowAction()), WindowServices });
    m_servicesAction->setObjectName("servicesAction");
    addHotKey(m_servicesAction, HotKey::services);

    m_servicesAction->setEnabled(settings()->hasMasterAdmin());
}

void TrayMenu::setupStatisticsMenu()
{
    m_statisticsMenu = new QMenu(this);
    m_statisticsMenu->setIcon(IconCache::icon(":/icons/chart_bar.png"));

    m_trafficAction = addMenuAction(m_statisticsMenu,
            { ":/icons/chart_bar.png", this, SLOT(onShowWindowAction()), WindowTraffic });
    m_trafficAction->setObjectName("trafficAction");
    addHotKey(m_trafficAction, HotKey::traffic);

    m_activityAction = addMenuAction(m_statisticsMenu,
            { ":/icons/document_tree.png", this, SLOT(onShowWindowAction()), WindowActivity });
    addHotKey(m_activityAction, HotKey::activity);

    m_connectionsAction = addMenuAction(m_statisticsMenu,
            { ":/icons/connect.png", this, SLOT(onShowWindowAction()), WindowConnections });
    m_connectionsAction->setObjectName("connectionsAction");
    addHotKey(m_connectionsAction, HotKey::connections);

    m_statisticsMenu->addSeparator();

    m_filterSimAction = addMenuAction(m_statisticsMenu,
            { ":/icons/filter.png", this, SLOT(onShowWindowAction()), WindowFilterSim });
    m_filterSimAction->setObjectName("filterSimAction");
    addHotKey(m_filterSimAction, HotKey::filterSim);
}

void TrayMenu::setupGraphsMenu()
{
    m_graphsMenu = new QMenu(this);
    m_graphsMenu->setIcon(IconCache::icon(":/icons/action_log.png"));

    m_graphAction = addMenuAction(m_graphsMenu,
            { QString(), this, SLOT(onShowWindowAction()), WindowGraph, /*checkable=*/true,
                    windowManager()->isWindowOpen(WindowGraph) });
    m_graphAction->setObjectName("graphAction");
    addHotKey(m_graphAction, HotKey::graph);

    m_graphActions = addGraphActions();

    m_graphsMenu->addSeparator();

    m_graphsAction = addMenuAction(m_graphsMenu,
            { ":/icons/action_log.png", this, SLOT(onShowWindowAction()), WindowGraphs });
    m_graphsAction->setObjectName("graphsAction");
}

void TrayMenu::setupBottomActions()
{
    m_quitAction =
            addMenuAction(this, { ":/icons/standby.png", windowManager(), SIGNAL(requestQuit()) });
    m_quitAction->setObjectName("quitAction");
    addHotKey(m_quitAction, HotKey::quit);

    m_trayMenuAction = addMenuPopupAction(this, tray::ActionShowTrayMenu);
    m_trayMenuAction->setObjectName("trayMenuAction");
}

QMenu *TrayMenu::addSelectMenu()
{
    auto menu = ControlUtil::createMenu(this);

    connect(menu, &QMenu::triggered, this,
            [this, menu](QAction *action) { selectTrayFlag(menu, action); });

    addMenu(menu);

    return menu;
}

QMenu *TrayMenu::addSelectMenu(const QList<const char *> &iniKeys, const QStringList &iconPaths)
{
    auto menu = addSelectMenu();

    int index = 0;
    for (const char *iniKey : iniKeys) {
        QAction *a = addMenuAction(menu, { iconPaths.at(index++) });

        addHotKey(a, iniKey);
    }

    return menu;
}

QAction *TrayMenu::addMenuPopupAction(QMenu *menu, tray::ActionType actionType)
{
    QAction *a = addMenuAction(
            this, { /*iconPath=*/ {}, /*receiver=*/nullptr, /*member=*/nullptr, actionType });
    a->setVisible(false);

    connect(a, &QAction::triggered, menu, [this, menu] { popupMenu(menu, m_popupPos); });

    return a;
}

QList<QAction *> TrayMenu::addFlagActions(int count, const char *member, const char *modifierIniKey)
{
    QList<QAction *> actions;

    for (int i = 0; i < count; ++i) {
        QAction *a = addMenuAction(
                this, { QString(), this, member, tray::ActionNone, /*checkable=*/true });

        if (i < MAX_FKEY_COUNT) {
            addHotKey(a, modifierIniKey);
        }

        actions.append(a);
    }

    return actions;
}

QList<QAction *> TrayMenu::addGraphActions()
{
    // The extra graphs' actions: the main graph's one is m_graphAction
    QList<QAction *> actions;

    for (int i = 1; i < IniGraph::maxCount; ++i) {
        QAction *a = addMenuAction(m_graphsMenu,
                { QString(), this, SLOT(switchGraphWindow()), /*userData=*/ {},
                        /*checkable=*/true });

        actions.append(a);
    }

    return actions;
}

bool TrayMenu::isEditEnabled() const
{
    return !settings()->isPasswordRequired();
}

void TrayMenu::updateMenuFlags()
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

    m_proxyMenu->setEnabled(editEnabled);
    selectProxyMenuAction(m_proxyMenu, conf().defaultProxyId());

    updateActionsEnabled(m_groupFlagActions, editEnabled);
    updateActionsEnabled(m_ruleActions, editEnabled);
}

void TrayMenu::updateGroupFlagActions()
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

void TrayMenu::updateRuleActions()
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

void TrayMenu::updateProxyActions()
{
    const auto proxyListModel = Fort::proxyListModel();

    m_proxyMenu->clear();

    addMenuAction(m_proxyMenu, { QString(), nullptr, nullptr, /*userData=*/0 });

    proxyListModel->addProxyItems([&](const QString &name, int proxyId) {
        QAction *a = addMenuAction(m_proxyMenu, { QString(), nullptr, nullptr, proxyId });
        a->setText(name);
    });

    retranslateProxyMenu();

#if defined(FORT_WIN7_COMPAT)
    const bool isProxyVisible = false; // no Proxy relay
#else
    const int proxiesCount = proxyListModel->rowCount();
    const bool isProxyVisible = (proxiesCount > 0);
#endif

    m_proxyMenu->menuAction()->setVisible(isProxyVisible);
}

void TrayMenu::updateGraphActions()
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

void TrayMenu::saveTrayFlags()
{
    conf().setFilterEnabled(m_filterEnabledAction->isChecked());
    iniUser().setProgSnoozeAlerts(m_snoozeAlertsAction->isChecked());

    conf().setBlockTrafficIndex(ControlUtil::selectedActionIndex(m_blockTrafficMenu));
    conf().setFilterMode(
            FirewallConf::FilterMode(ControlUtil::selectedActionIndex(m_filterModeMenu)));

    const QAction *proxyAction = m_proxyMenu->defaultAction();
    if (proxyAction) {
        conf().setDefaultProxyId(proxyAction->data().toUInt());
    }

    confManager()->saveFlags();

    updateMenuFlags();
}

void TrayMenu::onShowWindowAction()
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

void TrayMenu::switchGraphWindow()
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    const int graphId = action->data().toInt();

    windowManager()->switchGraphWindow(graphId);
}

void TrayMenu::switchTrayFlag(bool /*checked*/)
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    confirmSaveTrayFlags(tr("Are you sure to switch the \"%1\"?").arg(action->text()));
}

void TrayMenu::selectTrayFlag(QMenu *menu, QAction *action)
{
    if (action == menu->defaultAction())
        return;

    menu->setDefaultAction(action);

    confirmSaveTrayFlags(tr("Are you sure to select the \"%1\"?").arg(action->text()));
}

void TrayMenu::confirmSaveTrayFlags(const QString &question)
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
                    updateMenuFlags();
                }
            },
            question);
}

void TrayMenu::switchTrayGroupFlag(bool checked)
{
    const auto action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);

    const quint8 groupId = action->data().toUInt();

    confGroupManager()->updateGroupEnabled(groupId, checked);
}

void TrayMenu::switchTrayRuleFlag(bool checked)
{
    const auto action = qobject_cast<QAction *>(sender());

    const quint16 ruleId = action->data().toUInt();

    confRuleManager()->updateRuleEnabled(ruleId, checked);
}

void TrayMenu::updateActionHotKeys()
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

void TrayMenu::addHotKey(QAction *action, const char *iniKey)
{
    hotKeyManager()->addAction(action);

    m_actionIniKeys.append(iniKey);
}

void TrayMenu::updateHotKeys()
{
    hotKeyManager()->initialize(iniUser().hotKeyGlobal());
}

void TrayMenu::onWindowVisibilityChanged(WindowCode code, bool isVisible)
{
    if (code == WindowGraph) {
        m_graphAction->setChecked(isVisible);
    }
}
