#include "traymenu.h"

#include <algorithm>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confrulemanager.h>
#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <form/controls/menuutil.h>
#include <form/scenario/scenarioscontroller.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/hotkeymanager.h>
#include <manager/windowmanager.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <model/scenariolistmodel.h>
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

struct WindowActionInfo
{
    WindowCode code;
    const char *iconPath;
    const char *objectName;
    const char *hotKey; // nullptr: none
    const char *text; // translated in the TrayMenu's context
};

const WindowActionInfo windowActionInfos[] = {
    { WindowMain, ":/icons/fort.png", "mainAction", HotKey::main,
            QT_TRANSLATE_NOOP("TrayMenu", "My Fort") },
    { WindowPrograms, ":/icons/application.png", "programsAction", HotKey::programs,
            QT_TRANSLATE_NOOP("TrayMenu", "Programs") },
    { WindowOptions, ":/icons/cog.png", "optionsAction", HotKey::options,
            QT_TRANSLATE_NOOP("TrayMenu", "Options") },
    { WindowRules, ":/icons/script.png", "rulesAction", HotKey::rules,
            QT_TRANSLATE_NOOP("TrayMenu", "Rules") },
    { WindowZones, ":/icons/ip_class.png", "zonesAction", HotKey::zones,
            QT_TRANSLATE_NOOP("TrayMenu", "Zones") },
    { WindowGroups, ":/icons/application_double.png", "groupsAction", HotKey::groups,
            QT_TRANSLATE_NOOP("TrayMenu", "Groups") },
    { WindowSpeedLimits, ":/icons/speedometer.png", "speedLimitsAction", HotKey::speedLimits,
            QT_TRANSLATE_NOOP("TrayMenu", "Speed Limits") },
    { WindowProxies, ":/icons/link.png", "proxiesAction", HotKey::proxies,
            QT_TRANSLATE_NOOP("TrayMenu", "Proxies") },
    { WindowBinds, ":/icons/network_adapter.png", "bindsAction", HotKey::binds,
            QT_TRANSLATE_NOOP("TrayMenu", "Interfaces") },
    { WindowTimePeriods, ":/icons/clock.png", "timePeriodsAction", HotKey::timePeriods,
            QT_TRANSLATE_NOOP("TrayMenu", "Time Periods") },
    { WindowScenarios, ":/icons/luggage_brown.png", "scenariosAction", HotKey::scenarios,
            QT_TRANSLATE_NOOP("TrayMenu", "Scenarios") },
    { WindowPublishers, ":/icons/key.png", "publishersAction", /*hotKey=*/nullptr,
            QT_TRANSLATE_NOOP("TrayMenu", "Publishers") },
    { WindowServices, ":/icons/windows-48.png", "servicesAction", HotKey::services,
            QT_TRANSLATE_NOOP("TrayMenu", "Services") },
    { WindowOverview, ":/icons/info_rhombus.png", "overviewAction", /*hotKey=*/nullptr,
            QT_TRANSLATE_NOOP("TrayMenu", "Overview") },
    { WindowTraffic, ":/icons/chart_bar.png", "trafficAction", HotKey::traffic,
            QT_TRANSLATE_NOOP("TrayMenu", "Traffic") },
    { WindowActivity, ":/icons/pulse.png", "activityAction", HotKey::activity,
            QT_TRANSLATE_NOOP("TrayMenu", "Activity") },
    { WindowConnections, ":/icons/connect.png", "connectionsAction", HotKey::connections,
            QT_TRANSLATE_NOOP("TrayMenu", "Connections") },
    { WindowConnHistory, ":/icons/report.png", "connHistoryAction", HotKey::connHistory,
            QT_TRANSLATE_NOOP("TrayMenu", "Connections History") },
    { WindowFilterSim, ":/icons/filter.png", "filterSimAction", HotKey::filterSim,
            QT_TRANSLATE_NOOP("TrayMenu", "Filter Simulator") },
    { WindowGraph, /*iconPath=*/nullptr, "graphAction", HotKey::graph,
            QT_TRANSLATE_NOOP("TrayMenu", "Traffic Graph") },
    { WindowGraphs, ":/icons/action_log.png", "graphsAction", /*hotKey=*/nullptr,
            QT_TRANSLATE_NOOP("TrayMenu", "Graphs") },
};

const WindowActionInfo &windowActionInfo(WindowCode code)
{
    const auto it = std::find_if(std::cbegin(windowActionInfos), std::cend(windowActionInfos),
            [code](const WindowActionInfo &info) { return info.code == code; });
    Q_ASSERT(it != std::cend(windowActionInfos));

    return *it;
}

void setFlagAction(QAction *action, int id, bool checked, const QString &text)
{
    action->setText(text);
    action->setData(id);
    action->setChecked(checked);
}

void addSelectAction(QMenu *menu, int id, const QString &text)
{
    QAction *a = MenuUtil::addAction(menu, { QString(), nullptr, nullptr, id });
    a->setText(text);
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

// Only the selected action has an icon
void selectMenuActionByIcon(QMenu *menu, QAction *action, const QIcon &icon)
{
    const auto actions = menu->actions();
    for (QAction *a : actions) {
        a->setIcon((a == action) ? icon : QIcon());
    }

    MenuUtil::selectMenuAction(menu, action);
}

void selectProxyMenuAction(QMenu *menu, int proxyId)
{
    QAction *offAction = menu->actions().constFirst();
    QAction *proxyAction = MenuUtil::menuActionByData(menu, proxyId);
    if (!proxyAction) {
        proxyAction = offAction;
    }

    selectMenuActionByIcon(menu, proxyAction,
            (proxyAction != offAction) ? IconCache::icon(":/icons/link.png") : QIcon());
}

void selectScenarioMenuAction(QMenu *menu, int scenarioId)
{
    QAction *scenarioAction = MenuUtil::menuActionByData(menu, scenarioId);
    if (!scenarioAction)
        return; // the menu isn't filled yet

    selectMenuActionByIcon(menu, scenarioAction, IconCache::icon(":/icons/luggage_brown.png"));
}

}

TrayMenu::TrayMenu(QWidget *parent) : ClickableMenu(parent)
{
    setupUi();
    updateMenu();
    retranslateUi();

    setupConnections();
}

QAction *TrayMenu::windowAction(WindowCode code) const
{
    return MenuUtil::actionByData(m_windowActions, code);
}

QAction *TrayMenu::actionByType(tray::ActionType actionType) const
{
    QAction *const actions[] = {
        windowAction(WindowMain),
        windowAction(WindowPrograms),
        m_programsOrAlertAction,
        windowAction(WindowOptions),
        windowAction(WindowTraffic),
        windowAction(WindowConnections),
        windowAction(WindowGraph),
        windowAction(WindowActivity),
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
    retranslateWindowActions();

    m_optionsMenu->setTitle(tr("Options"));
    m_statisticsMenu->setTitle(tr("Statistics"));
    m_graphsMenu->setTitle(tr("Graphs"));

    m_filterEnabledAction->setText(tr("Filter Enabled"));
    m_snoozeAlertsAction->setText(tr("Snooze Alerts"));

    MenuUtil::setSelectMenuTexts(
            m_blockTrafficMenu, tr("Block Traffic"), FirewallConf::blockTrafficNames());
    MenuUtil::setSelectMenuTexts(
            m_filterModeMenu, tr("Filter Mode"), FirewallConf::filterModeNames());

    retranslateProxyMenu();

    m_scenarioMenu->setTitle(tr("Scenario"));
    updateScenarioActions(); // the default Scenario's name

    m_quitAction->setText(tr("Quit"));
}

void TrayMenu::popupAt(const QPoint &pos)
{
    MenuUtil::popupMenu(this, pos);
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

    hotKeyManager()->initialize(iniUser());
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

    // Queued: a menu's action may be the one that has changed the Scenarios.
    // The model's data is changed on each conf change too: only the renamed Scenario matters
    connect(scenarioListModel(), &ScenarioListModel::modelReset, this,
            &TrayMenu::updateScenarioActions, Qt::QueuedConnection);
    connect(confScenarioManager(), &ConfScenarioManager::scenarioUpdated, this,
            &TrayMenu::updateScenarioActions, Qt::QueuedConnection);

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

    m_proxyAllProgramsAction->setText(ProxyListModel::allProgramsText());
    m_proxyAllProgramsAction->setToolTip(ProxyListModel::allProgramsToolTip());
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
    addWindowActions(this, { WindowMain, WindowPrograms });

    m_programsOrAlertAction = MenuUtil::addAction(this, { QString() });
    m_programsOrAlertAction->setObjectName("programsOrAlertAction");
    m_programsOrAlertAction->setVisible(false);

    setupOptionsMenu();
    addMenu(m_optionsMenu);

    setupStatisticsMenu();
    addMenu(m_statisticsMenu);

    setupGraphsMenu();
    addMenu(m_graphsMenu);

    addSeparator();

    m_filterEnabledAction = MenuUtil::addAction(this,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchFilterEnabled,
                    /*checkable=*/true });
    m_filterEnabledAction->setObjectName("filterEnabledAction");
    hotKeyManager()->addAction(m_filterEnabledAction, HotKey::filter);

    m_snoozeAlertsAction = MenuUtil::addAction(this,
            { QString(), this, SLOT(switchTrayFlag(bool)), tray::ActionSwitchSnoozeAlerts,
                    /*checkable=*/true });
    m_snoozeAlertsAction->setObjectName("snoozeAlertsAction");
    m_snoozeAlertsAction->setIcon(IconUtil::checkableIcon(
            snoozeAlertsIconPath(/*snoozed=*/false), snoozeAlertsIconPath(/*snoozed=*/true)));
    hotKeyManager()->addAction(m_snoozeAlertsAction, HotKey::snoozeAlerts);

    m_blockTrafficMenu = addSelectMenu(blockTrafficIniKeys, FirewallConf::blockTrafficIconPaths());
    m_blockTrafficMenuAction =
            addMenuPopupAction(m_blockTrafficMenu, tray::ActionShowBlockTrafficMenu);
    m_blockTrafficMenuAction->setObjectName("blockTrafficMenuAction");

    m_filterModeMenu = addSelectMenu(filterModeIniKeys, FirewallConf::filterModeIconPaths());
    m_filterModeMenuAction = addMenuPopupAction(m_filterModeMenu, tray::ActionShowFilterModeMenu);
    m_filterModeMenuAction->setObjectName("filterModeMenuAction");

    m_proxyMenu = addSelectMenu();
    m_proxyMenu->setToolTipsVisible(true);

    m_scenarioMenu = MenuUtil::createMenu(this);
    connect(m_scenarioMenu, &QMenu::triggered, this, &TrayMenu::selectScenario);
    addMenu(m_scenarioMenu);
}

void TrayMenu::setupOptionsMenu()
{
    m_optionsMenu = new QMenu(this);
    m_optionsMenu->setIcon(IconCache::icon(":/icons/cog.png"));

    addWindowActions(m_optionsMenu, { WindowOptions, WindowRules, WindowZones });

    m_optionsMenu->addSeparator();

    addWindowActions(m_optionsMenu,
            { WindowGroups, WindowSpeedLimits, WindowProxies, WindowBinds, WindowTimePeriods,
                    WindowScenarios, WindowPublishers, WindowServices });

    windowAction(WindowServices)->setEnabled(settings()->hasMasterAdmin());
}

void TrayMenu::setupStatisticsMenu()
{
    m_statisticsMenu = new QMenu(this);
    m_statisticsMenu->setIcon(IconCache::icon(":/icons/chart_bar.png"));

    addWindowActions(m_statisticsMenu,
            { WindowOverview, WindowTraffic, WindowActivity, WindowConnections,
                    WindowConnHistory });

    m_statisticsMenu->addSeparator();

    addWindowAction(m_statisticsMenu, WindowFilterSim);
}

void TrayMenu::setupGraphsMenu()
{
    m_graphsMenu = new QMenu(this);
    m_graphsMenu->setIcon(IconCache::icon(":/icons/action_log.png"));

    QAction *graphAction = addWindowAction(m_graphsMenu, WindowGraph);
    MenuUtil::setActionCheckable(graphAction, windowManager()->isWindowOpen(WindowGraph));

    m_graphActions = addGraphActions();

    m_graphsMenu->addSeparator();

    addWindowAction(m_graphsMenu, WindowGraphs);
}

void TrayMenu::setupBottomActions()
{
    m_quitAction = MenuUtil::addAction(
            this, { ":/icons/standby.png", windowManager(), SIGNAL(requestQuit()) });
    m_quitAction->setObjectName("quitAction");
    hotKeyManager()->addAction(m_quitAction, HotKey::quit);

    m_trayMenuAction = addMenuPopupAction(this, tray::ActionShowTrayMenu);
    m_trayMenuAction->setObjectName("trayMenuAction");
}

QAction *TrayMenu::addWindowAction(QMenu *menu, WindowCode code)
{
    const WindowActionInfo &info = windowActionInfo(code);

    QAction *a =
            MenuUtil::addAction(menu, { info.iconPath, this, SLOT(onShowWindowAction()), code });
    a->setObjectName(info.objectName);

    if (info.hotKey) {
        hotKeyManager()->addAction(a, info.hotKey);
    }

    m_windowActions.append(a);

    return a;
}

void TrayMenu::addWindowActions(QMenu *menu, std::initializer_list<WindowCode> codes)
{
    for (const WindowCode code : codes) {
        addWindowAction(menu, code);
    }
}

void TrayMenu::retranslateWindowActions()
{
    for (QAction *a : std::as_const(m_windowActions)) {
        const auto code = WindowCode(a->data().toInt());

        a->setText(tr(windowActionInfo(code).text));
    }
}

QMenu *TrayMenu::addSelectMenu()
{
    auto menu = MenuUtil::createMenu(this);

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
        QAction *a = MenuUtil::addAction(menu, { iconPaths.at(index++) });

        hotKeyManager()->addAction(a, iniKey);
    }

    return menu;
}

QAction *TrayMenu::addMenuPopupAction(QMenu *menu, tray::ActionType actionType)
{
    QAction *a = MenuUtil::addAction(
            this, { /*iconPath=*/ {}, /*receiver=*/nullptr, /*member=*/nullptr, actionType });
    a->setVisible(false);

    connect(a, &QAction::triggered, menu, [this, menu] { MenuUtil::popupMenu(menu, m_popupPos); });

    return a;
}

QList<QAction *> TrayMenu::addFlagActions(int count, const char *member, const char *modifierIniKey)
{
    QList<QAction *> actions;

    for (int i = 0; i < count; ++i) {
        QAction *a = MenuUtil::addAction(
                this, { QString(), this, member, tray::ActionNone, /*checkable=*/true });

        if (i < MAX_FKEY_COUNT) {
            hotKeyManager()->addAction(a, modifierIniKey);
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
        QAction *a = MenuUtil::addAction(m_graphsMenu,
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
    MenuUtil::selectMenuAction(m_blockTrafficMenu, conf().blockTrafficIndex());

    m_filterModeMenu->setEnabled(editEnabled);
    MenuUtil::selectMenuAction(m_filterModeMenu, conf().filterMode());

    m_proxyMenu->setEnabled(editEnabled);
    selectProxyMenuAction(m_proxyMenu, conf().defaultProxy().proxyId);

    m_proxyAllProgramsAction->setEnabled(conf().defaultProxy().proxyId != 0);
    m_proxyAllProgramsAction->setChecked(conf().defaultProxy().allPrograms);

    m_scenarioMenu->setEnabled(editEnabled);
    selectScenarioMenuAction(m_scenarioMenu, conf().scenarioId());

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

    MenuUtil::addAction(m_proxyMenu, { QString(), nullptr, nullptr, /*userData=*/0 });

    proxyListModel->addProxyItems(
            [&](const QString &name, int proxyId) { addSelectAction(m_proxyMenu, proxyId, name); });

    m_proxyMenu->addSeparator();

    m_proxyAllProgramsAction = MenuUtil::addAction(
            m_proxyMenu, { QString(), nullptr, nullptr, QVariant(), /*checkable=*/true });

    retranslateProxyMenu();

    const bool isProxyVisible = (Proxy::isSupported() && proxyListModel->rowCount() > 0);

    m_proxyMenu->menuAction()->setVisible(isProxyVisible);
}

void TrayMenu::updateScenarioActions()
{
    const auto scenarioListModel = Fort::scenarioListModel();
    const int scenariosCount = scenarioListModel->rowCount();

    m_scenarioMenu->clear();

    for (int row = 0; row < scenariosCount; ++row) {
        const auto &scenarioRow = scenarioListModel->scenarioRowAt(row);

        addSelectAction(m_scenarioMenu, scenarioRow.scenarioId, scenarioRow.displayName());
    }

    selectScenarioMenuAction(m_scenarioMenu, conf().scenarioId());

    // Nothing to select from
    m_scenarioMenu->menuAction()->setVisible(scenariosCount > 1);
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

    conf().setBlockTrafficIndex(MenuUtil::selectedActionIndex(m_blockTrafficMenu));
    conf().setFilterMode(FirewallConf::FilterMode(MenuUtil::selectedActionIndex(m_filterModeMenu)));

    const QAction *proxyAction = m_proxyMenu->defaultAction();
    if (proxyAction) {
        conf().setDefaultProxy({
                .allPrograms = m_proxyAllProgramsAction->isChecked(),
                .proxyId = quint8(proxyAction->data().toUInt()),
        });
    }

    confManager()->saveIniUser();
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

    confirmSwitchTrayFlag(action);
}

void TrayMenu::selectTrayFlag(QMenu *menu, QAction *action)
{
    if (action == menu->defaultAction())
        return;

    // Beside the menu's selected one
    if (action->isCheckable()) {
        confirmSwitchTrayFlag(action);
        return;
    }

    menu->setDefaultAction(action);

    confirmSaveTrayFlags(tr("Are you sure to select the \"%1\"?").arg(action->text()));
}

void TrayMenu::confirmSwitchTrayFlag(const QAction *action)
{
    confirmSaveTrayFlags(tr("Are you sure to switch the \"%1\"?").arg(action->text()));
}

void TrayMenu::confirmSaveTrayFlags(const QString &question)
{
    confirmTrayChange(question, [this] { saveTrayFlags(); });
}

void TrayMenu::confirmTrayChange(
        const QString &question, const std::function<void()> &onConfirmed, bool isRequired)
{
    if (!isRequired && !iniUser().confirmTrayFlags()) {
        onConfirmed();
        return;
    }

    windowManager()->showQuestionBox(
            this,
            [=, this](bool confirmed) {
                if (confirmed) {
                    onConfirmed();
                } else {
                    updateMenuFlags();
                }
            },
            question);
}

void TrayMenu::selectScenario(const QAction *action)
{
    const int scenarioId = action->data().toInt();
    if (scenarioId == conf().scenarioId())
        return;

    const QString warning = ScenariosController::learntAppsDeletedWarning(scenarioId);

    confirmTrayChange(
            ScenariosController::switchQuestion(action->text(), warning),
            [=] { ScenariosController().switchScenario(scenarioId); },
            /*isRequired=*/!warning.isEmpty());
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

void TrayMenu::onWindowVisibilityChanged(WindowCode code, bool isVisible)
{
    if (code == WindowGraph) {
        windowAction(WindowGraph)->setChecked(isVisible);
    }
}
