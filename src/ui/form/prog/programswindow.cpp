#include "programswindow.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHeaderView>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <form/conn/appconnswindow.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/menuutil.h>
#include <form/controls/pushbutton.h>
#include <form/controls/searchfield.h>
#include <form/controls/selector/groupsselector.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogsizekeeper.h>
#include <form/rule/ruleswindow.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/windowmanager.h>
#include <model/applistmodel.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <model/rulelistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/net/actionrange.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "programeditdialog.h"
#include "programscontroller.h"

using namespace Fort;

namespace {

inline constexpr int APPS_HEADER_VERSION = 19;

const std::array timerMinuteValues = { -1, 1, 5, 10, 30, 60 * 1, 60 * 3, 60 * 6 };

QToolButton *createCheckableToolButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = ControlUtil::createFlatToolButton(iconPath, onClicked);

    c->setCheckable(true);
    c->setChecked(true);

    return c;
}

void setToolButtonCount(QToolButton *c, int count)
{
    const bool isEmpty = (count == 0);
    const auto text = isEmpty ? QString() : QString::number(count);

    c->setText(text);
    c->setVisible(!isEmpty);
}

}

ProgramsWindow::ProgramsWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new ProgramsController(this))
{
    setupUi();
    setupController();

    setupFormWindow(iniUser());
}

QString ProgramsWindow::iniGroup() const
{
    return IniUser::progWindowGroup();
}

AppListModel *ProgramsWindow::appListModel() const
{
    return ctrl()->appListModel();
}

void ProgramsWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    // Apps header
    {
        auto header = m_appListView->horizontalHeader();
        iniUser.setProgAppsHeader(header->saveState());
        iniUser.setProgAppsHeaderVersion(APPS_HEADER_VERSION);
    }

    confManager()->saveIniUser();
}

void ProgramsWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(800, 600));

    // Apps header
    if (iniUser.progAppsHeaderVersion() == APPS_HEADER_VERSION) {
        auto header = m_appListView->horizontalHeader();
        header->restoreState(iniUser.progAppsHeader());
    }

    // Apps rows
    m_appListView->setRowsHeight(qBound(0, iniUser.progAppsRowsHeight(), 999));
}

void ProgramsWindow::onWindowClosed()
{
    if (iniUser().progWindowAutoClearAlerts()) {
        ctrl()->clearAlerts();
    }
}

void ProgramsWindow::setupController()
{
    ctrl()->initialize();

    connect(ctrl(), &ProgramsController::retranslateUi, this, &ProgramsWindow::retranslateUi);

    retranslateUi();
}

void ProgramsWindow::retranslateUi()
{
    this->unsetLocale();

    m_timerMenu->setTitle(tr("Timer"));
    retranslateTimerMenuActions();

    m_btEdit->setText(tr("Edit"));
    m_actAllowApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW));
    m_actBlockApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_BLOCK));
    m_actAskApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK));
    m_actKillApp->setText(tr("Kill Process"));
    m_actAddApp->setText(tr("Add"));
    m_actAddWildcard->setText(tr("Add Wildcard"));
    m_actEditApp->setText(tr("Edit"));
    m_actRemoveApp->setText(tr("Remove"));

    m_groupsMenu->setTitle(AppListModel::columnName(AppListColumn::Groups));
    m_actSelectRule->setText(QCoreApplication::translate("RuleSelector", "Select Rule"));
    m_proxyMenu->setTitle(AppListModel::columnName(AppListColumn::Proxy));

    m_actAppCopyPath->setText(tr("Copy Path"));
    m_actAppOpenFolder->setText(tr("Open Folder"));
    m_actAppConns->setText(tr("Connections"));

    m_actReviewAlerts->setText(tr("Review Alerts"));
    m_actDeleteAlertedApps->setText(tr("Remove Alerted Programs"));
    m_actClearAlerts->setText(tr("Clear Alerts"));
    m_actPurgeApps->setText(tr("Purge Obsolete"));
    m_actFindApps->setText(tr("Find"));

    m_btAllowApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ALLOW));
    m_btBlockApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_BLOCK));
    m_btAskApp->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK));
    m_btRemoveApp->setText(tr("Remove"));
    m_btFilter->setToolTip(tr("Filters"));
    m_btClearFilter->setText(tr("Clear Filters"));
    m_cbFilterAlerted->setText(tr("Alerts"));
    m_cbFilterWildcard->setText(tr("Wildcard Paths"));
    m_cbFilterParked->setText(tr("Parked"));
    m_cbFilterAsk->setText(ActionRange::actionTypeText(FORT_RULE_FILTER_ACTION_ASK));
    m_cbFilterKillProcess->setText(tr("Kill Process"));
    m_cbFilterObsolete->setText(tr("Obsolete"));
    m_cbFilterSystem->setText(tr("System"));
    m_btFilterGroups->retranslateUi();
    m_btFilterGroups->menuButton()->setToolTip(tr("Filter by Groups"));

    appListModel()->refreshTexts();

    m_appInfoRow->retranslateUi();

    this->setWindowTitle(tr("Programs"));
}

void ProgramsWindow::retranslateTimerMenuActions()
{
    const QStringList list = { tr("Disable"), tr("1 minute"), tr("5 minutes"), tr("10 minutes"),
        tr("30 minutes"), tr("1 hour"), tr("3 hours"), tr("6 hours") };

    MenuUtil::setActionTexts(m_timerMenuActions->actions(), list);
}

void ProgramsWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Table
    setupTableApps();
    setupTableAppsHeader();

    // App Info Row
    setupAppInfoRow();

    // Actions on apps table's current changed
    setupTableAppsChanged();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_appListView, 1);
    layout->addWidget(m_appInfoRow);

    this->setLayout(layout);

    // After the Sort States' buttons are in the layout: a parentless widget shown is a window
    updateSortStateCounts();

    // Accept File Drops
    setAcceptDrops(true);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(800, 400);
}

QLayout *ProgramsWindow::setupHeader()
{
    // Edit Menu
    setupEditMenu();

    // Toolbar buttons
    auto toolbarButtonsLayout = setupToolbarButtonsLayout();

    // Search edit line
    setupEditSearch();

    // Filter button
    setupFilter();

    // Sort States
    auto sortStatesLayout = setupSortStatesLayout();

    // Header buttons
    m_headerButtons = new HeaderButtons();

    auto layout = new QHBoxLayout();
    layout->addWidget(m_btEdit);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addLayout(toolbarButtonsLayout);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addWidget(m_editSearch);
    layout->addWidget(m_btFilter);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addLayout(sortStatesLayout);
    layout->addStretch();
    layout->addWidget(m_headerButtons);

    return layout;
}

QLayout *ProgramsWindow::setupToolbarButtonsLayout()
{
    m_btAllowApp = ControlUtil::createFlatToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW));
    m_btAllowApp->setObjectName("btAllowApp");
    m_btBlockApp = ControlUtil::createFlatToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK));
    m_btBlockApp->setObjectName("btBlockApp");
    m_btAskApp = ControlUtil::createFlatToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK));
    m_btAskApp->setObjectName("btAskApp");
    m_btRemoveApp = ControlUtil::createFlatToolButton(":/icons/delete.png");
    m_btRemoveApp->setObjectName("btRemoveApp");

    connect(m_btAllowApp, &QAbstractButton::clicked, m_actAllowApp, &QAction::trigger);
    connect(m_btBlockApp, &QAbstractButton::clicked, m_actBlockApp, &QAction::trigger);
    connect(m_btAskApp, &QAbstractButton::clicked, m_actAskApp, &QAction::trigger);
    connect(m_btRemoveApp, &QAbstractButton::clicked, m_actRemoveApp, &QAction::trigger);

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btAllowApp, m_btBlockApp, m_btAskApp, m_btRemoveApp });
    layout->setSpacing(0);

    return layout;
}

void ProgramsWindow::setupEditMenu()
{
    auto menu = MenuUtil::createMenu(this);

    setupEditMenuStateActions(menu);
    menu->addSeparator();

    setupEditMenuProgramActions(menu);
    menu->addSeparator();

    setupEditMenuAssignActions(menu);
    menu->addSeparator();

    setupEditMenuPathActions(menu);
    menu->addSeparator();

    setupEditMenuAlertActions(menu);
    menu->addSeparator();

    setupEditMenuMiscActions(menu);

    setupEditMenuConnections();

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(menu);
}

void ProgramsWindow::setupEditMenuStateActions(QMenu *menu)
{
    m_timerMenu = menu->addMenu(IconCache::icon(":/icons/time.png"), QString());
    setupTimerMenuActions();

    m_actAllowApp = menu->addAction(
            IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW)),
            QString());
    m_actAllowApp->setObjectName("actAllowApp");
    m_actAllowApp->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_A));

    m_actBlockApp = menu->addAction(
            IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK)),
            QString());
    m_actBlockApp->setObjectName("actBlockApp");
    m_actBlockApp->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_B));

    m_actAskApp = menu->addAction(
            IconCache::icon(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK)),
            QString());
    m_actAskApp->setObjectName("actAskApp");
    m_actAskApp->setShortcut(QKeyCombination(Qt::ALT, Qt::Key_S));

    m_actKillApp = menu->addAction(IconCache::icon(":/icons/scull.png"), QString());
    m_actKillApp->setObjectName("actKillApp");
    m_actKillApp->setShortcut(QKeyCombination(Qt::CTRL | Qt::ALT, Qt::Key_K));
}

void ProgramsWindow::setupEditMenuProgramActions(QMenu *menu)
{
    m_actAddApp = menu->addAction(IconCache::icon(":/icons/add.png"), QString());
    m_actAddApp->setObjectName("actAddApp");
    m_actAddApp->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actAddWildcard = menu->addAction(IconCache::icon(":/icons/coding.png"), QString());
    m_actAddWildcard->setObjectName("actAddWildcard");
    m_actAddWildcard->setShortcut(QKeyCombination(Qt::CTRL | Qt::ALT, Qt::Key_N));

    m_actEditApp = menu->addAction(IconCache::icon(":/icons/pencil.png"), QString());
    m_actEditApp->setObjectName("actEditApp");
    m_actEditApp->setShortcut(Qt::Key_Enter);

    m_actRemoveApp = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveApp->setObjectName("actRemoveApp");
    m_actRemoveApp->setShortcut(Qt::Key_Delete);
}

void ProgramsWindow::setupEditMenuAssignActions(QMenu *menu)
{
    setupGroupsMenu(menu);

    m_actSelectRule = menu->addAction(IconCache::icon(":/icons/script.png"), QString());
    m_actSelectRule->setObjectName("actSelectRule");

    setupProxyMenu(menu);
}

void ProgramsWindow::setupEditMenuPathActions(QMenu *menu)
{
    m_actAppCopyPath = menu->addAction(IconCache::icon(":/icons/page_copy.png"), QString());
    m_actAppCopyPath->setObjectName("actAppCopyPath");
    m_actAppCopyPath->setShortcut(QKeyCombination(Qt::CTRL | Qt::SHIFT, Qt::Key_C));

    m_actAppOpenFolder = menu->addAction(IconCache::icon(":/icons/folder.png"), QString());
    m_actAppOpenFolder->setObjectName("actAppOpenFolder");
    m_actAppOpenFolder->setShortcut(QKeyCombination(Qt::CTRL | Qt::SHIFT, Qt::Key_O));

    m_actAppConns = menu->addAction(IconCache::icon(":/icons/connect.png"), QString());
    m_actAppConns->setObjectName("actAppConns");
}

void ProgramsWindow::setupEditMenuAlertActions(QMenu *menu)
{
    m_actReviewAlerts = menu->addAction(IconCache::icon(":/icons/error.png"), QString());
    m_actReviewAlerts->setObjectName("actReviewAlerts");
    m_actDeleteAlertedApps = menu->addAction(QString());
    m_actDeleteAlertedApps->setObjectName("actDeleteAlertedApps");
    m_actClearAlerts = menu->addAction(QString());
    m_actClearAlerts->setObjectName("actClearAlerts");
}

void ProgramsWindow::setupEditMenuMiscActions(QMenu *menu)
{
    m_actPurgeApps = menu->addAction(IconCache::icon(":/icons/recycle.png"), QString());
    m_actPurgeApps->setObjectName("actPurgeApps");
    m_actPurgeApps->setShortcut(QKeyCombination(Qt::CTRL | Qt::ALT, Qt::Key_P));

    m_actFindApps = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actFindApps->setObjectName("actFindApps");
    m_actFindApps->setShortcut(QKeySequence::Find);
}

void ProgramsWindow::setupEditMenuConnections()
{
    connect(m_actSelectRule, &QAction::triggered, this, &ProgramsWindow::selectRuleForSelectedApps);
    connect(m_actAllowApp, &QAction::triggered, this,
            [&] { updateSelectedApps(App::ActionAllow); });
    connect(m_actBlockApp, &QAction::triggered, this,
            [&] { updateSelectedApps(App::ActionBlock); });
    connect(m_actAskApp, &QAction::triggered, this, [&] { updateSelectedApps(App::ActionAsk); });
    connect(m_actKillApp, &QAction::triggered, this,
            [&] { updateSelectedApps(App::ActionKillProcess); });
    connect(m_actAddApp, &QAction::triggered, this, &ProgramsWindow::addNewProgram);
    connect(m_actAddWildcard, &QAction::triggered, this, &ProgramsWindow::addNewWildcard);
    connect(m_actEditApp, &QAction::triggered, this, &ProgramsWindow::editSelectedPrograms);
    connect(m_actRemoveApp, &QAction::triggered, this, &ProgramsWindow::deleteSelectedApps);

    connect(m_actAppCopyPath, &QAction::triggered, this, [&] { m_appInfoRow->appCopyPath(); });
    connect(m_actAppOpenFolder, &QAction::triggered, this, [&] { m_appInfoRow->appOpenFolder(); });
    connect(m_actAppConns, &QAction::triggered, this, &ProgramsWindow::openAppConnsWindow);

    connect(m_actReviewAlerts, &QAction::triggered, this,
            [&] { windowManager()->showProgramAlertWindow(); });
    connect(m_actDeleteAlertedApps, &QAction::triggered, this, &ProgramsWindow::deleteAlertedApps);
    connect(m_actClearAlerts, &QAction::triggered, this, &ProgramsWindow::clearAlerts);
    connect(m_actPurgeApps, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this, [&] { ctrl()->purgeApps(); },
                tr("Are you sure to remove all non-existent programs?"));
    });
}

void ProgramsWindow::setupTimerMenuActions()
{
    m_timerMenuActions = new QActionGroup(m_timerMenu);

    for (int minutes : timerMinuteValues) {
        auto a = m_timerMenu->addAction(QString());
        a->setData(minutes);

        m_timerMenuActions->addAction(a);
    }

    connect(m_timerMenuActions, &QActionGroup::triggered, this, [&](QAction *a) {
        const int minutes = a->data().toInt();
        ctrl()->updateAppsTimer(selectedAppIdList(), minutes);
    });
}

void ProgramsWindow::setupGroupsMenu(QMenu *menu)
{
    m_groupsMenuLayout = new QVBoxLayout();

    m_groupsMenu = MenuUtil::createMenuByLayout(m_groupsMenuLayout, menu);
    m_groupsMenu->setObjectName("groupsMenu");
    m_groupsMenu->setIcon(IconCache::icon(":/icons/application_double.png"));

    menu->addMenu(m_groupsMenu);

    connect(m_groupsMenu, &QMenu::aboutToShow, this, &ProgramsWindow::updateGroupsMenu);
}

void ProgramsWindow::updateGroupsMenu()
{
    ControlUtil::clearLayout(m_groupsMenuLayout);

    const auto appIdList = selectedAppIdList();
    const auto masks = selectedAppsGroupsMasks(appIdList);

    const auto groupsModel = groupListModel();
    const int count = qMin(groupsModel->rowCount(), ConfUtil::groupMaxCount());

    for (int row = 0; row < count; ++row) {
        const auto &groupRow = groupsModel->groupRowAt(row);
        m_groupsMenuLayout->addWidget(createGroupMenuCheckBox(appIdList, groupRow, masks));
    }
}

std::pair<quint32, quint32> ProgramsWindow::selectedAppsGroupsMasks(
        const QVector<qint64> &appIdList) const
{
    quint32 allMask = appIdList.isEmpty() ? 0 : quint32(-1);
    quint32 anyMask = 0;

    for (const qint64 appId : appIdList) {
        const quint32 groups = confAppManager()->appById(appId).groups;
        allMask &= groups;
        anyMask |= groups;
    }

    return { allMask, anyMask };
}

QCheckBox *ProgramsWindow::createGroupMenuCheckBox(const QVector<qint64> &appIdList,
        const GroupRow &groupRow, std::pair<quint32, quint32> masks)
{
    const quint32 bit = (quint32(1) << (groupRow.groupId - 1));
    const bool isAll = (masks.first & bit) != 0;
    const bool isMixed = !isAll && (masks.second & bit) != 0;

    Qt::CheckState state = Qt::Unchecked;
    if (isAll) {
        state = Qt::Checked;
    } else if (isMixed) {
        state = Qt::PartiallyChecked;
    }

    auto cb = new QCheckBox(GroupListModel::menuLabel(groupRow), m_groupsMenu);
    cb->setTristate(isMixed);
    cb->setCheckState(state);

    connect(cb, &QCheckBox::clicked, this, [this, cb, appIdList, groupId = groupRow.groupId] {
        if (cb->isTristate()) {
            cb->setTristate(false);
            cb->setCheckState(Qt::Checked);
        }
        ctrl()->updateAppsGroup(appIdList, groupId, cb->isChecked());
    });

    return cb;
}

void ProgramsWindow::selectRuleForSelectedApps()
{
    const auto appIdList = selectedAppIdList();
    if (appIdList.isEmpty())
        return;

    auto rulesDialog = RulesWindow::showRulesDialog(Rule::assignedRuleTypes(), this);

    connect(rulesDialog, &RulesWindow::ruleSelected, this,
            [this, appIdList](const RuleRow &ruleRow) {
                ctrl()->addAppsRule(appIdList, ruleRow.ruleId);
            });
}

void ProgramsWindow::setupProxyMenu(QMenu *menu)
{
    m_proxyMenu = menu->addMenu(IconCache::icon(":/icons/link.png"), QString());
    m_proxyMenu->setObjectName("proxyMenu");

    m_proxyMenuActions = new QActionGroup(m_proxyMenu);
    m_proxyMenuActions->setExclusive(true);

    connect(m_proxyMenu, &QMenu::aboutToShow, this, &ProgramsWindow::updateProxyMenu);
    connect(m_proxyMenuActions, &QActionGroup::triggered, this, [this](const QAction *a) {
        ctrl()->updateAppsProxy(selectedAppIdList(), quint8(a->data().toUInt()));
    });
}

void ProgramsWindow::updateProxyMenu()
{
    m_proxyMenu->clear();

    const int commonProxyId = selectedAppsCommonProxyId(selectedAppIdList());

    addProxyMenuAction(
            QCoreApplication::translate("ProgNetworkPage", "No Proxy"), 0, commonProxyId);
    addProxyMenuAction(ProxyListModel::defaultProxyText(), App::ProxyIdDefault, commonProxyId);

    if (proxyListModel()->rowCount() > 0) {
        m_proxyMenu->addSeparator();
    }

    proxyListModel()->addProxyItems([this, commonProxyId](const QString &name, int proxyId) {
        addProxyMenuAction(name, quint8(proxyId), commonProxyId);
    });
}

int ProgramsWindow::selectedAppsCommonProxyId(const QVector<qint64> &appIdList) const
{
    int commonProxyId = -1;

    for (const qint64 appId : appIdList) {
        const int proxyId = int(confAppManager()->appById(appId).proxyId);
        if (commonProxyId < 0) {
            commonProxyId = proxyId;
        } else if (commonProxyId != proxyId) {
            return -1;
        }
    }

    return commonProxyId;
}

void ProgramsWindow::addProxyMenuAction(const QString &text, quint8 proxyId, int commonProxyId)
{
    auto a = m_proxyMenu->addAction(text);
    a->setData(int(proxyId));
    a->setCheckable(true);
    a->setChecked(int(proxyId) == commonProxyId);

    m_proxyMenuActions->addAction(a);
}

void ProgramsWindow::setupEditSearch()
{
    m_editSearch = ControlUtil::createSearchEdit(
            [&](const QString &text) { appListModel()->setTextFilter(text); });

    ControlUtil::setupFindAction(m_actFindApps, m_editSearch);

    connect(this, &ProgramsWindow::aboutToShow, m_editSearch, qOverload<>(&QWidget::setFocus));
}

void ProgramsWindow::setupFilter()
{
    setupFilterCheckBoxes();
    setupFilterGroups();
    setupFilterClear();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbFilterAlerted);
    layout->addWidget(m_cbFilterWildcard);
    layout->addWidget(m_cbFilterParked);
    layout->addWidget(m_cbFilterAsk);
    layout->addWidget(m_cbFilterKillProcess);
    layout->addWidget(m_cbFilterObsolete);
    layout->addWidget(m_cbFilterSystem);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_btFilterGroups);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_btClearFilter, 0, Qt::AlignCenter);

    auto menu = MenuUtil::createMenuByLayout(layout, this);

    m_btFilter = ControlUtil::createButton(QString());
    m_btFilter->setObjectName("btFilter");
    m_btFilter->setMenu(menu);

    const auto refreshFilter = [&] {
        m_btFilter->setIcon(IconUtil::filterIcon(appListModel()->hasFilters()));
    };

    refreshFilter();

    connect(appListModel(), &AppListModel::filtersChanged, this, refreshFilter);
}

void ProgramsWindow::setupFilterCheckBoxes()
{
    m_cbFilterAlerted =
            ControlUtil::createCheckStateBox(":/icons/error.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterAlerted, m_cbFilterAlerted->checkState());
            });
    m_cbFilterAlerted->setObjectName("cbFilterAlerted");

    m_cbFilterWildcard =
            ControlUtil::createCheckStateBox(":/icons/coding.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterWildcard, m_cbFilterWildcard->checkState());
            });
    m_cbFilterWildcard->setObjectName("cbFilterWildcard");

    m_cbFilterParked =
            ControlUtil::createCheckStateBox(":/icons/parking.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterParked, m_cbFilterParked->checkState());
            });
    m_cbFilterParked->setObjectName("cbFilterParked");

    m_cbFilterAsk = ControlUtil::createCheckStateBox(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK), Qt::PartiallyChecked,
            [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterAsk, m_cbFilterAsk->checkState());
            });
    m_cbFilterAsk->setObjectName("cbFilterAsk");

    m_cbFilterKillProcess =
            ControlUtil::createCheckStateBox(":/icons/scull.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterKillProcess, m_cbFilterKillProcess->checkState());
            });
    m_cbFilterKillProcess->setObjectName("cbFilterKillProcess");

    m_cbFilterObsolete =
            ControlUtil::createCheckStateBox(":/icons/recycle.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterObsolete, m_cbFilterObsolete->checkState());
            });
    m_cbFilterObsolete->setObjectName("cbFilterObsolete");

    m_cbFilterSystem =
            ControlUtil::createCheckStateBox(":/icons/windows-48.png", Qt::PartiallyChecked, [&] {
                appListModel()->setFilterValue(
                        AppListModel::FilterSystem, m_cbFilterSystem->checkState());
            });
    m_cbFilterSystem->setObjectName("cbFilterSystem");
}

void ProgramsWindow::setupFilterGroups()
{
    m_btFilterGroups = new GroupsSelector();
    m_btFilterGroups->setObjectName("btFilterGroups");
    m_btFilterGroups->menuButton()->setFlat(true);
    m_btFilterGroups->hideListWindowButton();
    m_btFilterGroups->setIsTristate(true);
    m_btFilterGroups->enableNoGroupItem();

    connect(m_btFilterGroups, &GroupsSelector::maskChanged, this, [this] {
        appListModel()->setFilterGroups(m_btFilterGroups->mask(),
                m_btFilterGroups->uncheckedMask(), m_btFilterGroups->noGroupState());
    });
}

void ProgramsWindow::setupFilterClear()
{
    m_btClearFilter = ControlUtil::createFlatToolButton(":/icons/broom.png", [&] {
        appListModel()->clearFilters();

        m_cbFilterAlerted->setCheckState(Qt::PartiallyChecked);
        m_cbFilterWildcard->setCheckState(Qt::PartiallyChecked);
        m_cbFilterParked->setCheckState(Qt::PartiallyChecked);
        m_cbFilterAsk->setCheckState(Qt::PartiallyChecked);
        m_cbFilterKillProcess->setCheckState(Qt::PartiallyChecked);
        m_cbFilterObsolete->setCheckState(Qt::PartiallyChecked);
        m_cbFilterSystem->setCheckState(Qt::PartiallyChecked);
        m_btFilterGroups->setMask(0);
        m_btFilterGroups->setUncheckedMask(0);
        m_btFilterGroups->setNoGroupState(Qt::PartiallyChecked);
    });
    m_btClearFilter->setObjectName("btClearFilter");
}

QLayout *ProgramsWindow::setupSortStatesLayout()
{
    m_btSortAllowed = createCheckableToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
            [&] { onSortStateClicked(AppListModel::SortAllowed); });
    m_btSortAllowed->setObjectName("btSortAllowed");
    m_btSortBlocked = createCheckableToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK),
            [&] { onSortStateClicked(AppListModel::SortBlocked); });
    m_btSortBlocked->setObjectName("btSortBlocked");
    m_btSortAsked =
            createCheckableToolButton(ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK),
                    [&] { onSortStateClicked(AppListModel::SortAsked); });
    m_btSortAsked->setObjectName("btSortAsked");
    m_btSortAlerted = createCheckableToolButton(
            ":/icons/error.png", [&] { onSortStateClicked(AppListModel::SortAlerted); });
    m_btSortAlerted->setObjectName("btSortAlerted");

    appListModel()->setSortState(qBound(AppListModel::SortNone,
            AppListModel::SortState(iniUser().progWindowSortState()), AppListModel::SortAsked));

    const auto refreshSortStates = [&] {
        const auto sortState = appListModel()->sortState();

        m_btSortAllowed->setChecked(sortState == AppListModel::SortAllowed);
        m_btSortBlocked->setChecked(sortState == AppListModel::SortBlocked);
        m_btSortAsked->setChecked(sortState == AppListModel::SortAsked);
        m_btSortAlerted->setChecked(sortState == AppListModel::SortAlerted);
    };

    refreshSortStates();

    connect(appListModel(), &AppListModel::sortStateChanged, this, refreshSortStates);

    // Layout
    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btSortAllowed, m_btSortBlocked, m_btSortAsked, m_btSortAlerted });
    layout->setSpacing(0);

    return layout;
}

void ProgramsWindow::setupTableApps()
{
    m_appListView = new TableView();
    m_appListView->setObjectName("appListView");
    m_appListView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_appListView->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_appListView->setSortingEnabled(true);
    m_appListView->setModel(appListModel());

    m_appListView->setMenu(m_btEdit->menu());

    connect(m_appListView, &TableView::activated, m_actEditApp, &QAction::trigger);

    m_appListView->keepSelectionByIds();
}

void ProgramsWindow::setupTableAppsHeader()
{
    auto header = m_appListView->horizontalHeader();

    header->setSectionResizeMode(int(AppListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppListColumn::Zones), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Filters), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Rule), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Groups), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Group), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppListColumn::SpeedLimits), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Proxy), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Scheduled), QHeaderView::Fixed);
    header->setSectionResizeMode(int(AppListColumn::Action), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppListColumn::FilePath), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppListColumn::CreationTime), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppListColumn::Notes), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(AppListColumn::Name), 300);
    header->resizeSection(int(AppListColumn::Zones), 30);
    header->resizeSection(int(AppListColumn::Filters), 30);
    header->resizeSection(int(AppListColumn::Rule), 30);
    header->resizeSection(int(AppListColumn::Groups), 30);
    header->resizeSection(int(AppListColumn::Group), 150);
    header->resizeSection(int(AppListColumn::SpeedLimits), 30);
    header->resizeSection(int(AppListColumn::Proxy), 30);
    header->resizeSection(int(AppListColumn::Scheduled), 30);
    header->resizeSection(int(AppListColumn::Action), 100);
    header->resizeSection(int(AppListColumn::FilePath), 270);
    header->resizeSection(int(AppListColumn::CreationTime), 130);
    header->resizeSection(int(AppListColumn::Notes), 200);

    // Hidden columns
    header->setSectionHidden(int(AppListColumn::Group), /*hide=*/true);
    header->setSectionHidden(int(AppListColumn::Notes), /*hide=*/true);

    header->setSectionsMovable(true);
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(int(AppListColumn::CreationTime), Qt::DescendingOrder);

    ControlUtil::setupHeaderMenu(
            header, [](int column) { return AppListModel::columnName(AppListColumn(column)); });
}

void ProgramsWindow::setupAppInfoRow()
{
    m_appInfoRow = new AppInfoRow([&] { return appListCurrentPath(); });
    m_appInfoRow->setObjectName("appInfoRow");

    connect(m_appListView, &TableView::currentIndexChanged, m_appInfoRow, &AppInfoRow::refresh);
}

void ProgramsWindow::setupTableAppsChanged()
{
    refreshTableAppsChanged();

    connect(m_appListView, &TableView::currentIndexChanged, this,
            &ProgramsWindow::refreshTableAppsChanged);
    connect(groupListModel(), &QAbstractItemModel::modelReset, this,
            &ProgramsWindow::refreshTableAppsChanged);
}

void ProgramsWindow::refreshTableAppsChanged()
{
    const int appIndex = appListCurrentIndex();
    const bool appSelected = (appIndex >= 0);
    m_timerMenu->setEnabled(appSelected);
    m_groupsMenu->setEnabled(appSelected && groupListModel()->rowCount() > 0);
    m_actSelectRule->setEnabled(appSelected);
    m_proxyMenu->setEnabled(appSelected && Proxy::isSupported());
    m_actAllowApp->setEnabled(appSelected);
    m_actBlockApp->setEnabled(appSelected);
    m_actAskApp->setEnabled(appSelected);
    m_actKillApp->setEnabled(appSelected);
    m_actEditApp->setEnabled(appSelected);
    m_actRemoveApp->setEnabled(appSelected);
    m_actAppCopyPath->setEnabled(appSelected);
    m_actAppOpenFolder->setEnabled(appSelected);
    m_actAppConns->setEnabled(appSelected);
    m_btAllowApp->setEnabled(appSelected);
    m_btBlockApp->setEnabled(appSelected);
    m_btAskApp->setEnabled(appSelected);
    m_btRemoveApp->setEnabled(appSelected);
    m_appInfoRow->setVisible(appSelected);
}

void ProgramsWindow::onSortStateClicked(int sortState)
{
    if (sortState == appListModel()->sortState()) {
        sortState = AppListModel::SortNone;
    }

    appListModel()->setSortState(AppListModel::SortState(sortState));

    iniUser().setProgWindowSortState(sortState);
}

void ProgramsWindow::updateSortStateCounts()
{
    const auto refreshSortStateCounts = [&] {
        const AppStatesCount asc = appListModel()->appStatesCount();

        setToolButtonCount(m_btSortAllowed, asc.allowed);
        setToolButtonCount(m_btSortBlocked, asc.blocked);
        setToolButtonCount(m_btSortAsked, asc.asked);
        setToolButtonCount(m_btSortAlerted, asc.alerted);
    };

    refreshSortStateCounts();

    connect(appListModel(), &AppListModel::modelReset, this, refreshSortStateCounts);
    connect(appListModel(), &AppListModel::dataChanged, this, refreshSortStateCounts);
}

bool ProgramsWindow::editProgramByPath(const QString &appPath)
{
    if (checkAppEditFormOpened())
        return false;

    const App app = confAppManager()->appByPath(appPath);

    openAppEditForm(app);

    return true;
}

ProgramEditDialog *ProgramsWindow::openProgramByPath(
        const QString &appPath, qint64 appId, FormWindow *parentForm)
{
    ProgramEditDialog *formAppEdit = nullptr;

    const App app = confAppManager()->appByIdOrPath(appId, appPath);

    const OpenAppEditDialogArgs a = {
        .app = app,
        .appIdList = {},
        .parentForm = parentForm,
        .dialog = formAppEdit,
    };

    openAppEditDialog(a);

    ControlUtil::deleteOnClose(formAppEdit);

    return formAppEdit;
}

void ProgramsWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat("text/uri-list")) {
        event->acceptProposedAction();
    }
}

void ProgramsWindow::dropEvent(QDropEvent *event)
{
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty())
        return;

    const QString filePath = urls.first().toLocalFile();
    if (filePath.isEmpty())
        return;

    const auto appPath = FileUtil::networkPath(FileUtil::toNativeSeparators(filePath));

    if (editProgramByPath(appPath)) {
        event->acceptProposedAction();
    }
}

void ProgramsWindow::addNewProgram()
{
    openAppEditForm({});
}

void ProgramsWindow::addNewWildcard()
{
    AppRow appRow;
    appRow.isWildcard = true;

    openAppEditForm(appRow);
}

void ProgramsWindow::editSelectedPrograms()
{
    const auto appIdList = selectedAppIdList();
    if (appIdList.isEmpty())
        return;

    const auto &appRow = appListCurrentRow();
    if (appRow.isNull())
        return;

    openAppEditForm(appRow, appIdList);
}

void ProgramsWindow::openAppConnsWindow()
{
    const auto &appRow = appListCurrentRow();
    if (appRow.isNull())
        return;

    auto connsWindow = new AppConnsWindow(appRow, /*parent=*/nullptr, /*opener=*/this);
    ControlUtil::deleteOnClose(connsWindow);

    connect(windowManager(), &WindowManager::aboutToCloseAllWindows, connsWindow, &QWidget::close);

    // The program's edits; the deleted one's connections stay
    const qint64 appId = appRow.appId;
    connect(confAppManager(), &ConfAppManager::appUpdated, connsWindow, [=] {
        const App app = confAppManager()->appById(appId);
        if (app.isValid()) {
            connsWindow->setApp(app);
        }
    });

    WidgetWindow::showWidget(connsWindow);
}

bool ProgramsWindow::checkAppEditFormOpened() const
{
    if (m_formAppEdit && m_formAppEdit->isVisible()) {
        WidgetWindow::showWidget(m_formAppEdit);
        return true;
    }
    return false;
}

void ProgramsWindow::openAppEditForm(const App &app, const QVector<qint64> &appIdList)
{
    const OpenAppEditDialogArgs a = {
        .app = app,
        .appIdList = appIdList,
        .parentForm = this,
        .dialog = m_formAppEdit,
    };

    openAppEditDialog(a);
}

void ProgramsWindow::openAppEditDialog(const OpenAppEditDialogArgs &a)
{
    if (!a.dialog) {
        a.dialog = new ProgramEditDialog(a.parentForm);

        a.dialog->setExcludeFromCapture(
                a.parentForm ? a.parentForm->excludeFromCapture() : iniUser().excludeFromCapture());

        new DialogSizeKeeper(a.dialog, IniUser::progEditDialogGroup(), Qt::Horizontal);
    }

    a.dialog->initialize(a.app, a.appIdList);

    WidgetWindow::showWidget(a.dialog);

    a.dialog->shrinkToContentsLater();

    if (a.parentForm) {
        a.dialog->centerTo(a.parentForm);
    }
}

void ProgramsWindow::updateSelectedApps(App::Action action)
{
    ctrl()->updateAppsBlocked(selectedAppIdList(), action);
}

void ProgramsWindow::deleteSelectedApps()
{
    const auto appIdList = selectedAppIdList();
    const QStringList appNames = getAppListNames(appIdList);

    // The next program takes the first removed one's row
    const int row = m_appListView->selectedRows().value(0, -1);

    windowManager()->showConfirmBox(
            this,
            [=, this] {
                m_appListView->selectRowOnReset(row);
                ctrl()->deleteApps(appIdList);
            },
            tr("Are you sure to remove selected program(s)?")
                    // App names
                    + "\n\n" + appNames.join('\n'));
}

void ProgramsWindow::deleteAlertedApps()
{
    windowManager()->showConfirmBox(
            this, [=, this] { ctrl()->deleteAlertedApps(); },
            tr("Are you sure to remove alerted programs?"));
}

void ProgramsWindow::clearAlerts()
{
    windowManager()->showConfirmBox(
            this, [=, this] { ctrl()->clearAlerts(); }, tr("Are you sure to clear alerts?"));
}

int ProgramsWindow::appListCurrentIndex() const
{
    return m_appListView->currentRow();
}

const AppRow &ProgramsWindow::appListCurrentRow() const
{
    return appListModel()->appRowAt(appListCurrentIndex());
}

QString ProgramsWindow::appListCurrentPath() const
{
    const auto &appRow = appListCurrentRow();
    return appRow.isNull() ? QString() : appRow.appPath;
}

QStringList ProgramsWindow::getAppListNames(const QVector<qint64> &appIdList, int maxCount) const
{
    QStringList list;

    const int n = appIdList.size();
    for (int i = 0; i < n;) {
        const qint64 appId = appIdList[i];
        const auto app = confAppManager()->appById(appId);

        ++i;
        list.append(QString("%1) ").arg(i) + app.appName);

        if (i >= maxCount && i < n) {
            list.append("...");
            i = n - 1;
        }
    }

    return list;
}

QVector<qint64> ProgramsWindow::selectedAppIdList() const
{
    return appListModel()->idsByRows(m_appListView->selectedRows());
}
