#include "trafficwindow.h"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimeEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/menuutil.h>
#include <form/controls/searchfield.h>
#include <form/controls/tableview.h>
#include <form/opt/pages/optmainpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/appstatmodel.h>
#include <model/traflistmodel.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "trafficcontroller.h"
#include "trafficgraph.h"

using namespace Fort;

namespace {

inline constexpr int APP_LIST_HEADER_VERSION = 1;

}

TrafficWindow::TrafficWindow(QWidget *parent) :
    FormWindow(parent),
    m_ctrl(new TrafficController(this)),
    m_appStatModel(new AppStatModel(this)),
    m_trafListModel(new TrafListModel(this))
{
    setupUi();

    appStatModel()->initialize();
    trafListModel()->initialize();

    setupController();

    setupFormWindow(iniUser());
}

QString TrafficWindow::iniGroup() const
{
    return IniUser::statWindowGroup();
}

QStringList TrafficWindow::trafUnitNames()
{
    return { tr("Adaptive"), tr("Bytes"), "KB", "MB", "GB", "TB", "PB" };
}

void TrafficWindow::selectTrafTab(int index)
{
    m_tabBar->setCurrentIndex(index);
}

void TrafficWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    // App List
    {
        auto header = m_appListView->horizontalHeader();
        iniUser.setStatAppListHeader(header->saveState());
        iniUser.setStatAppListHeaderVersion(APP_LIST_HEADER_VERSION);
    }

    iniUser.setStatWindowTrafSplit(m_splitter->saveState());

    confManager()->saveIniUser();
}

void TrafficWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(800, 600));

    // App List
    if (iniUser.statAppListHeaderVersion() == APP_LIST_HEADER_VERSION) {
        auto header = m_appListView->horizontalHeader();
        header->restoreState(iniUser.statAppListHeader());
    }

    // Traf Table
    m_tabBar->setCurrentIndex(savedTrafTabIndex());

    m_btGraph->setChecked(iniUser.statTrafGraph());

    m_splitter->restoreState(iniUser.statWindowTrafSplit());
}

void TrafficWindow::setupController()
{
    connect(ctrl(), &TrafficController::retranslateUi, this, &TrafficWindow::retranslateUi);

    emit ctrl()->retranslateUi();
}

void TrafficWindow::retranslateUi()
{
    this->unsetLocale();

    m_btEdit->setText(tr("Edit"));
    m_actAddProgram->setText(tr("Add Program"));
    m_actRemoveApp->setText(tr("Remove Program"));
    m_actResetTotal->setText(tr("Reset Total"));
    m_actClearAll->setText(tr("Clear All"));
    m_actFindApps->setText(tr("Find"));

    m_btRefresh->setText(tr("Refresh"));

    m_traphUnits->setText(tr("Units:"));
    retranslateTrafUnitNames();

    m_btGroupByApps->setToolTip(tr("Group by Programs") + "\n\n"
            + tr("Only the paths of a wildcard Program are grouped, after their next start."
                 "\n\nA path added as a Program of its own stays apart."));

    appStatModel()->refreshTexts();

    retranslateTabBar();

    m_btGraph->setToolTip(tr("Graph"));

    trafListModel()->refreshTexts();

    m_appInfoRow->retranslateUi();

    this->setWindowTitle(tr("Traffic"));
}

void TrafficWindow::retranslateTrafUnitNames()
{
    ControlUtil::setComboBoxTexts(m_comboTrafUnit, trafUnitNames());

    updateTrafUnit();
    updateTableTrafUnit();
}

void TrafficWindow::retranslateTabBar()
{
    const QStringList list = { tr("Hourly"), tr("Daily"), tr("Monthly"), tr("Total") };

    int index = 0;
    for (const auto &v : list) {
        m_tabBar->setTabText(index++, v);
    }
}

void TrafficWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // App List
    setupAppListView();
    setupAppListHeader();

    // Tab Bar
    setupTabBar();

    // Traf Table
    setupTableTraf();
    setupTableTrafType();
    setupTableTrafApp();
    setupTableTrafTime();
    setupTableTrafHeader();

    // Traffic Graph
    setupTrafficGraph();

    // Traf Stack
    setupStackTraf();

    // Splitter
    setupSplitter();

    // App Info Row
    setupAppInfoRow();

    // Actions on app list view's current changed
    setupAppListViewChanged();

    // Layout
    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_splitter, 1);
    layout->addWidget(m_appInfoRow);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 400);
}

QLayout *TrafficWindow::setupHeader()
{
    setupClearMenu();
    setupEditSearch();
    setupRefresh();
    setupTrafUnits();
    setupGroupByAppsButton();
    setupTrafGraphButton();

    // Header buttons
    m_headerButtons = new HeaderButtons(OptMainPage::TabStatistics);
    m_headerButtons->setSeparatorVisible(true);

    auto layout = ControlUtil::createHLayoutByWidgets({ m_btEdit, ControlUtil::createVSeparator(),
            m_editSearch, ControlUtil::createVSeparator(), m_btRefresh,
            /*stretch*/ nullptr, m_traphUnits, m_comboTrafUnit, m_btGroupByApps, m_btGraph,
            m_headerButtons });

    return layout;
}

void TrafficWindow::setupClearMenu()
{
    auto menu = MenuUtil::createMenu(this);

    m_actAddProgram = menu->addAction(IconCache::icon(":/icons/application.png"), QString());
    m_actAddProgram->setObjectName("actAddProgram");
    m_actAddProgram->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actRemoveApp = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveApp->setObjectName("actRemoveApp");
    m_actRemoveApp->setShortcut(Qt::Key_Delete);

    m_actResetTotal = menu->addAction(QString());
    m_actResetTotal->setObjectName("actResetTotal");
    m_actClearAll = menu->addAction(IconCache::icon(":/icons/broom.png"), QString());
    m_actClearAll->setObjectName("actClearAll");

    m_actFindApps = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actFindApps->setObjectName("actFindApps");
    m_actFindApps->setShortcut(QKeySequence::Find);

    connect(m_actAddProgram, &QAction::triggered, this, [&] {
        const auto &appStatRow = currentAppStatRow();

        if (!appStatRow.isNull()) {
            windowManager()->openProgramEditForm(appStatRow.appPath, appStatRow.confAppId, this);
        }
    });
    connect(m_actRemoveApp, &QAction::triggered, this, [&] {
        // The current row may change while the box is shown
        const StatApp app = currentStatApp();
        if (app.isNull())
            return;

        windowManager()->showConfirmBox(
                this, [=, this] { ctrl()->deleteStatApp(app); },
                (app.confAppId == 0) ? tr("Are you sure to remove statistics for selected program?")
                                     : tr("Are you sure to remove statistics for all paths of "
                                          "selected program?"));
    });
    connect(m_actResetTotal, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this, [&] { ctrl()->resetAppTotals(); },
                tr("Are you sure to reset total statistics?"));
    });
    connect(m_actClearAll, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this,
                [&] {
                    m_appListView->clearSelection();
                    ctrl()->clearTraffic();
                },
                tr("Are you sure to clear all statistics?"));
    });

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(menu);
}

void TrafficWindow::setupRefresh()
{
    m_btRefresh = ControlUtil::createFlatToolButton(":/icons/arrow_refresh_small.png", [&] {
        ctrl()->flushTraffic();

        appStatModel()->refresh();
        trafListModel()->reset();
    });
    m_btRefresh->setObjectName("btRefresh");
}

void TrafficWindow::setupEditSearch()
{
    m_editSearch = ControlUtil::createSearchEdit(
            [&](const QString &text) { appStatModel()->setTextFilter(text); });

    ControlUtil::setupFindAction(m_actFindApps, m_editSearch);
}

void TrafficWindow::setupTrafUnits()
{
    m_traphUnits = ControlUtil::createLabel();

    m_comboTrafUnit = ControlUtil::createComboBox(QStringList(), [&](int index) {
        if (iniUser().statTrafUnit() == index)
            return;

        iniUser().setStatTrafUnit(index);
        updateTableTrafUnit();

        confManager()->saveIniUser();
    });
    m_comboTrafUnit->setObjectName("comboTrafUnit");
    m_comboTrafUnit->setMinimumWidth(100);
}

void TrafficWindow::setupGroupByAppsButton()
{
    const bool groupByApps = iniUser().statTrafGroupByApps();

    appStatModel()->setGroupByApps(groupByApps);

    // The icon of the wildcard Programs: only their paths are grouped
    m_btGroupByApps = ControlUtil::createIconToolButton(":/icons/coding.png");
    m_btGroupByApps->setObjectName("btGroupByApps");
    m_btGroupByApps->setCheckable(true);
    m_btGroupByApps->setChecked(groupByApps);

    connect(m_btGroupByApps, &QToolButton::toggled, this, &TrafficWindow::onGroupByAppsToggled);
}

void TrafficWindow::setupTrafGraphButton()
{
    m_btGraph = ControlUtil::createIconToolButton(":/icons/table_chart.png");
    m_btGraph->setObjectName("btGraph");
    m_btGraph->setCheckable(true);

    connect(m_btGraph, &QToolButton::toggled, this, &TrafficWindow::onTrafGraphToggled);
}

void TrafficWindow::setupAppListView()
{
    m_appListView = new TableView();
    m_appListView->setObjectName("appListView");
    m_appListView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_appListView->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_appListView->setSortingEnabled(true);
    m_appListView->setModel(appStatModel());
    m_appListView->keepSelectionByIds();

    m_appListView->setMenu(m_btEdit->menu());

    connect(m_appListView, &TableView::doubleClicked, m_actAddProgram, &QAction::trigger);
}

void TrafficWindow::setupAppListHeader()
{
    auto header = m_appListView->horizontalHeader();

    header->setSectionResizeMode(int(AppStatColumn::Program), QHeaderView::Interactive);
    header->setSectionResizeMode(int(AppStatColumn::Download), QHeaderView::Stretch);
    header->setSectionResizeMode(int(AppStatColumn::Upload), QHeaderView::Stretch);

    header->resizeSection(int(AppStatColumn::Program), 240);

    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(int(AppStatColumn::Download), Qt::DescendingOrder);
}

void TrafficWindow::setupTabBar()
{
    m_tabBar = new QTabBar();
    m_tabBar->setObjectName("tabBar");
    m_tabBar->setShape(QTabBar::RoundedNorth);

    for (int n = 4; --n >= 0;) {
        m_tabBar->addTab(QString());
    }

    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tabBar, &QTabBar::customContextMenuRequested, this, &TrafficWindow::showTabBarMenu);
}

void TrafficWindow::setupTableTraf()
{
    m_tableTraf = new TableView();
    m_tableTraf->setObjectName("tableTraf");
    m_tableTraf->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableTraf->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_tableTraf->setModel(trafListModel());

    connect(m_tableTraf, &TableView::doubleClicked, this, [&](const QModelIndex &index) {
        m_appListView->selectCell(0);
        m_tableTraf->selectCell(index.row());
    });
}

void TrafficWindow::setupTableTrafType()
{
    updateTrafType();

    connect(m_tabBar, &QTabBar::currentChanged, this, &TrafficWindow::updateTrafType);
}

void TrafficWindow::setupTableTrafApp()
{
    updateTrafApp();

    connect(m_appListView, &TableView::currentIndexChanged, this, &TrafficWindow::updateTrafApp);
}

void TrafficWindow::setupTableTrafTime()
{
    updateAppListTime();

    connect(m_tableTraf, &TableView::currentIndexChanged, this, &TrafficWindow::updateAppListTime);
}

void TrafficWindow::setupTableTrafHeader()
{
    auto header = m_tableTraf->horizontalHeader();

    header->setSectionResizeMode(0, QHeaderView::Fixed);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(3, QHeaderView::Stretch);

    const auto refreshTableTrafHeader = [&] {
        auto hh = m_tableTraf->horizontalHeader();
        hh->resizeSection(0, qBound(150, qRound(hh->width() * 0.3f), 180));
    };

    refreshTableTrafHeader();

    connect(header, &QHeaderView::geometriesChanged, this, refreshTableTrafHeader);
}

void TrafficWindow::setupTrafficGraph()
{
    m_trafficGraph = new TrafficGraph(trafListModel());
    m_trafficGraph->setObjectName("trafficGraph");
}

void TrafficWindow::setupStackTraf()
{
    m_stackTraf = new QStackedWidget();
    m_stackTraf->addWidget(m_tableTraf);
    m_stackTraf->addWidget(m_trafficGraph);
}

void TrafficWindow::setupSplitter()
{
    auto layout = ControlUtil::createVLayoutByWidgets({ m_tabBar, m_stackTraf }, /*margin=*/0);

    auto trafWidget = ControlUtil::wrapToWidget(layout);

    m_splitter = new QSplitter();
    m_splitter->addWidget(m_appListView);
    m_splitter->addWidget(trafWidget);
}

void TrafficWindow::setupAppInfoRow()
{
    m_appInfoRow = new AppInfoRow([&] {
        const auto &appStatRow = currentAppStatRow();
        return appStatRow.isNull() ? QString() : appStatRow.appPath;
    });
    m_appInfoRow->setObjectName("appInfoRow");

    connect(m_appListView, &TableView::currentIndexChanged, m_appInfoRow, &AppInfoRow::refresh);
}

void TrafficWindow::setupAppListViewChanged()
{
    const auto refreshAppListViewChanged = [&] {
        const bool appSelected = (appListCurrentIndex() > 0);
        m_actAddProgram->setEnabled(appSelected);
        m_actRemoveApp->setEnabled(appSelected);
        m_appInfoRow->setVisible(appSelected);
    };

    refreshAppListViewChanged();

    connect(m_appListView, &TableView::currentIndexChanged, this, refreshAppListViewChanged);
}

void TrafficWindow::updateTrafType()
{
    const auto trafType = TrafUnitType::TrafType(m_tabBar->currentIndex());

    appStatModel()->setType(trafType);
    appStatModel()->setTrafTime(-1);

    trafListModel()->setType(trafType);
}

void TrafficWindow::updateTrafApp(const QModelIndex &index)
{
    if (!index.isValid()) {
        m_appListView->selectCell(0);
        return;
    }

    const bool oldHasApp = trafListModel()->hasApp();

    trafListModel()->setApp(currentStatApp());

    if (oldHasApp && !trafListModel()->hasApp()) {
        updateTrafType();
        updateAppListTime();
    }
}

void TrafficWindow::updateAppListTime(const QModelIndex &index)
{
    if (!index.isValid()) {
        // The graph doesn't show the selected period: it's the latest one
        const qint32 trafTime = m_btGraph->isChecked() ? -1 : appStatModel()->trafTime();
        const int row = trafListModel()->rowByTime(trafTime, appStatModel()->type());

        if (row >= 0) {
            m_tableTraf->selectCell(row);
            return;
        }
    }

    if (trafListModel()->hasApp())
        return;

    const auto &trafficRow = trafListModel()->trafficRowAt(tableTrafCurrentIndex());
    const qint32 trafTime =
            trafficRow.isNull() ? trafListModel()->maxTrafTime() : trafficRow.trafTime;

    appStatModel()->setTrafTime(trafTime);
}

void TrafficWindow::selectLatestTrafTime()
{
    if (appStatModel()->trafTime() <= 0)
        return; // selected on the traffic list's reset

    m_tableTraf->selectCell(0);

    // Not updated by the table with a selected program
    appStatModel()->setTrafTime(trafListModel()->trafficRowAt(0).trafTime);
}

void TrafficWindow::updateTrafUnit()
{
    m_comboTrafUnit->setCurrentIndex(iniUser().statTrafUnit());
}

void TrafficWindow::updateTableTrafUnit()
{
    const auto trafUnit = TrafUnitType::TrafUnit(iniUser().statTrafUnit());

    appStatModel()->setUnit(trafUnit);
    trafListModel()->setUnit(trafUnit);
}

void TrafficWindow::onGroupByAppsToggled(bool checked)
{
    // A group's row is of its first app, but shows the last one's path.
    // The groups are known only with the grouping: one of the calls returns the same id
    const qint64 lastAppId = appStatModel()->lastAppId(m_appListView->keptCurrentId());

    appStatModel()->setGroupByApps(checked);

    m_appListView->selectIdOnReset(appStatModel()->groupAppId(lastAppId));

    iniUser().setStatTrafGroupByApps(checked);

    confManager()->saveIniUser();
}

void TrafficWindow::onTrafGraphToggled(bool checked)
{
    if (checked) {
        selectLatestTrafTime();
    }

    m_stackTraf->setCurrentWidget(checked ? static_cast<QWidget *>(m_trafficGraph) : m_tableTraf);

    if (iniUser().statTrafGraph() == checked)
        return;

    iniUser().setStatTrafGraph(checked);

    confManager()->saveIniUser();
}

int TrafficWindow::appListCurrentIndex() const
{
    return m_appListView->currentRow();
}

const AppStatRow &TrafficWindow::currentAppStatRow() const
{
    return appStatModel()->appStatRowAt(appListCurrentIndex());
}

StatApp TrafficWindow::currentStatApp() const
{
    return appStatModel()->statAppAt(appListCurrentIndex());
}

int TrafficWindow::tableTrafCurrentIndex() const
{
    return m_tableTraf->currentRow();
}

int TrafficWindow::savedTrafTabIndex() const
{
    return qBound(0, Fort::iniUser().statTrafTabIndex(), m_tabBar->count() - 1);
}

void TrafficWindow::showTabBarMenu(const QPoint &pos)
{
    const int tabIndex = m_tabBar->tabAt(pos);
    if (tabIndex < 0)
        return;

    auto menu = MenuUtil::createMenu();
    ControlUtil::deleteOnClose(menu);

    auto a = new QAction(tr("Make Active When Window Opens"), menu);
    a->setCheckable(true);
    a->setChecked(tabIndex == savedTrafTabIndex());

    connect(a, &QAction::triggered, this,
            [tabIndex] { Fort::iniUser().setStatTrafTabIndex(tabIndex); });

    menu->addAction(a);

    menu->popup(m_tabBar->mapToGlobal(pos));
}
