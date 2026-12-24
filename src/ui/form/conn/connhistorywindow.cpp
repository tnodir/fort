#include "connhistorywindow.h"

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
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/searchfield.h>
#include <form/controls/tableview.h>
#include <form/opt/pages/optmainpage.h>
#include <form/traf/trafficwindow.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connhistorymodel.h>
#include <model/trafhistorymodel.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>

#include "connhistorycontroller.h"
#include "connhistoryfilterarea.h"
#include "trafhistorygraph.h"

using namespace Fort;

namespace {

inline constexpr int connsHeaderVersion = 1;
inline constexpr int trafHeaderVersion = 1;

const char *const connsHeaderName = "connsHeader";
const char *const trafHeaderName = "trafHeader";

}

ConnHistoryWindow::ConnHistoryWindow(QWidget *parent) :
    ConnBaseWindow(parent),
    m_ctrl(new ConnHistoryController(this)),
    m_connsModel(new ConnHistoryModel(this)),
    m_trafModel(new TrafHistoryModel(this))
{
    setupUi();

    connsModel()->initialize();
    trafModel()->initialize();

    setupController();

    setupFormWindow(iniUser());
}

QString ConnHistoryWindow::iniGroup() const
{
    return IniUser::connHistoryWindowGroup();
}

void ConnHistoryWindow::saveWindowState(bool /*wasVisible*/)
{
    saveIniWindowGeometry();

    saveIniWindowHeader(m_connsView->horizontalHeader(), connsHeaderName, connsHeaderVersion);
    saveIniWindowHeader(m_trafView->horizontalHeader(), trafHeaderName, trafHeaderVersion);

    iniUser().setConnHistoryGraphSplit(m_trafSplitter->saveState());

    confManager()->saveIniUser();
}

void ConnHistoryWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(1100, 600));

    restoreIniWindowHeader(m_connsView->horizontalHeader(), connsHeaderName, connsHeaderVersion);
    restoreIniWindowHeader(m_trafView->horizontalHeader(), trafHeaderName, trafHeaderVersion);

    // The saved hidden columns may be of another group
    updateTrafGroup();

    m_btGraph->setChecked(iniUser().connHistoryGraph());

    m_trafSplitter->restoreState(iniUser().connHistoryGraphSplit());
}

void ConnHistoryWindow::showEvent(QShowEvent *event)
{
    FormWindow::showEvent(event);

    activateTab(/*isShown=*/true);
}

void ConnHistoryWindow::hideEvent(QHideEvent *event)
{
    FormWindow::hideEvent(event);

    activateTab(/*isShown=*/false);
}

void ConnHistoryWindow::setupController()
{
    connect(ctrl(), &ConnHistoryController::retranslateUi, this, &ConnHistoryWindow::retranslateUi);

    connect(confManager(), &ConfManager::iniChanged, this, &ConnHistoryWindow::updateHistEnabled);

    emit ctrl()->retranslateUi();
}

void ConnHistoryWindow::retranslateUi()
{
    this->unsetLocale();

    retranslateEditMenu();
    m_actFilterHost->setText(tr("Filter by Host"));
    m_actShowConns->setText(tr("Show Connections"));
    m_actRemoveApp->setText(tr("Remove Program's History"));

    m_filterArea->retranslateUi();

    m_btRefresh->setText(tr("Refresh"));
    m_btRefresh->setToolTip(tr("Traffic of a period over 30 days is not refreshed automatically"));

    retranslateTrafUnits();
    retranslateTabRow();

    updateHistEnabled();
    updateTotals();

    connsModel()->refreshTexts();
    trafModel()->refreshTexts();
    m_trafGraph->refreshTexts();

    appInfoRow()->retranslateUi();

    this->setWindowTitle(tr("Connections History"));
}

void ConnHistoryWindow::retranslateTrafUnits()
{
    m_labelTrafUnits->setText(tr("Units:"));

    ControlUtil::setComboBoxTexts(m_comboTrafUnit, TrafficWindow::trafUnitNames());
    m_comboTrafUnit->setCurrentIndex(iniUser().connHistoryTrafUnit());
}

void ConnHistoryWindow::retranslateTabRow()
{
    m_tabBar->setTabText(TabConns, tr("Connections"));
    m_tabBar->setTabText(TabTraffic, tr("Traffic"));

    m_labelTrafGroup->setText(tr("Group by:"));

    // By the TrafHistoryGroup
    ControlUtil::setComboBoxTexts(m_comboTrafGroup, { tr("Programs"), tr("Hosts"), tr("Details") },
            int(trafModel()->group()));
    m_comboTrafGroup->setItemData(int(TrafHistoryGroup::Details),
            tr("By the program, host, port, protocol and direction"), Qt::ToolTipRole);

    m_btGraph->setToolTip(tr("Graph"));
}

void ConnHistoryWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Tabs
    setupTabRow();

    // Connections
    setupConnsView();
    setupConnsHeader();

    // Traffic
    setupTrafView();
    setupTrafHeader();
    setupTrafGraph();
    setupTrafSplitter();

    // Hint instead of the tables
    setupHintLabel();

    m_stack = new QStackedWidget();
    m_stack->addWidget(m_connsView);
    m_stack->addWidget(m_trafSplitter);
    m_stack->addWidget(m_labelHint);

    // Totals
    setupTotals();

    setupHeaderConnections();

    // App Info Row
    setupAppInfoRow({ m_connsView, m_trafView });

    setupModel(connsModel(), m_connsView);
    setupModel(trafModel(), m_trafView);

    // Actions on the tab's and current row's change
    setupCurrentRowChanged();

    updateTrafUnit();

    // Layout
    auto tabRow = ControlUtil::createHLayoutByWidgets(
            { m_tabBar, m_filterArea->comboPeriod(), /*stretch*/ nullptr, m_trafOptionsRow },
            /*margin=*/0);

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addLayout(tabRow);
    layout->addWidget(m_stack, 1);
    layout->addWidget(m_labelTotals);
    layout->addWidget(appInfoRow());

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 400);
}

QLayout *ConnHistoryWindow::setupHeader()
{
    setupEditMenu();
    setupEditSearch([&](const QString & /*text*/) { updateFilter(); });
    setupFilterArea();
    setupRefresh();
    setupTrafUnits();
    setupHistEnabled();

    // Header buttons
    m_headerButtons = new HeaderButtons(OptMainPage::TabStatistics);
    m_headerButtons->setSeparatorVisible(true);

    return ControlUtil::createHLayoutByWidgets({ editButton(), ControlUtil::createVSeparator(),
            editSearch(), m_filterArea, ControlUtil::createVSeparator(), m_btRefresh,
            /*stretch*/ nullptr, m_btHistEnabled, ControlUtil::createVSeparator(), m_labelTrafUnits,
            m_comboTrafUnit, m_headerButtons });
}

void ConnHistoryWindow::setupFilterActions(QMenu *menu)
{
    m_actFilterHost = menu->addAction(IconCache::icon(":/icons/hostname.png"), QString());
    m_actFilterHost->setObjectName("actFilterHost");

    m_actShowConns = menu->addAction(IconCache::icon(":/icons/connect.png"), QString());
    m_actShowConns->setObjectName("actShowConns");
}

void ConnHistoryWindow::setupRemoveActions(QMenu *menu)
{
    menu->addSeparator();

    m_actRemoveApp = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveApp->setObjectName("actRemoveApp");
}

void ConnHistoryWindow::setupFilterArea()
{
    m_filterArea = new ConnHistoryFilterArea();
    m_filterArea->setObjectName("filterArea");

    connect(m_filterArea, &ConnHistoryFilterArea::filterChanged, this,
            &ConnHistoryWindow::updateFilter);
}

void ConnHistoryWindow::setupRefresh()
{
    m_btRefresh = ControlUtil::createFlatToolButton(
            ":/icons/arrow_refresh_small.png", [&] { currentModel()->reload(); });
    m_btRefresh->setObjectName("btRefresh");
}

void ConnHistoryWindow::setupTrafUnits()
{
    m_labelTrafUnits = ControlUtil::createLabel();

    m_comboTrafUnit = ControlUtil::createComboBox(QStringList(), [&](int index) {
        if (iniUser().connHistoryTrafUnit() == index)
            return;

        iniUser().setConnHistoryTrafUnit(index);
        confManager()->saveIniUser();

        updateTrafUnit();
        updateTotals();
        m_trafGraph->refreshTexts();
    });
    m_comboTrafUnit->setObjectName("comboTrafUnit");
    m_comboTrafUnit->setMinimumWidth(100);
}

void ConnHistoryWindow::setupHistEnabled()
{
    m_btHistEnabled = ControlUtil::createFlagToolButton(":/icons/disk.png", [&] {
        ctrl()->saveHistEnabled(m_btHistEnabled->isChecked());

        updateHistEnabled();
    });
    m_btHistEnabled->setObjectName("btHistEnabled");
}

void ConnHistoryWindow::setupTabRow()
{
    m_tabBar = new QTabBar();
    m_tabBar->setObjectName("tabBar");
    m_tabBar->setShape(QTabBar::RoundedNorth);

    m_tabBar->addTab(IconCache::icon(":/icons/connect.png"), QString());
    m_tabBar->addTab(IconCache::icon(":/icons/chart_bar.png"), QString());

    setupTrafGroup();
    setupGraphButton();

    m_trafOptionsRow = ControlUtil::wrapToWidget(ControlUtil::createHLayoutByWidgets(
            { m_labelTrafGroup, m_comboTrafGroup, m_btGraph }, /*margin=*/0));
}

void ConnHistoryWindow::setupTrafGroup()
{
    m_labelTrafGroup = ControlUtil::createLabel();

    m_comboTrafGroup = ControlUtil::createComboBox(
            QStringList(), [&](int index) { setTrafGroup(TrafHistoryGroup(index)); });
    m_comboTrafGroup->setObjectName("comboTrafGroup");
    m_comboTrafGroup->setMinimumWidth(100);
}

void ConnHistoryWindow::setupGraphButton()
{
    m_btGraph = ControlUtil::createIconToolButton(":/icons/table_chart.png");
    m_btGraph->setObjectName("btGraph");
    m_btGraph->setCheckable(true);

    connect(m_btGraph, &QToolButton::toggled, this, &ConnHistoryWindow::onGraphToggled);
}

void ConnHistoryWindow::setupConnsView()
{
    m_connsView = createConnView(connsModel(), "connsView");

    connect(m_connsView, &TableView::doubleClicked, addProgramAction(), &QAction::trigger);
}

void ConnHistoryWindow::setupConnsHeader()
{
    struct ColumnInfo
    {
        bool hidden = false;
        ConnHistoryColumn column;
        int width;
    };

    static constexpr ColumnInfo columnInfos[] = {
        { .column = ConnHistoryColumn::Program, .width = 170 },
        { .hidden = true, .column = ConnHistoryColumn::FileName, .width = 140 },
        { .hidden = true, .column = ConnHistoryColumn::FilePath, .width = 300 },
        { .hidden = true, .column = ConnHistoryColumn::ProcessId, .width = 60 },
        { .column = ConnHistoryColumn::Protocol, .width = 60 },
        { .hidden = true, .column = ConnHistoryColumn::LocalIp, .width = 100 },
        { .hidden = true, .column = ConnHistoryColumn::LocalPort, .width = 80 },
        { .column = ConnHistoryColumn::RemoteHostName, .width = 140 },
        { .column = ConnHistoryColumn::RemoteIp, .width = 100 },
        { .column = ConnHistoryColumn::RemotePort, .width = 80 },
        { .column = ConnHistoryColumn::Country, .width = 30 },
        { .column = ConnHistoryColumn::Direction, .width = 30 },
        { .hidden = true, .column = ConnHistoryColumn::Reason, .width = 30 },
        { .column = ConnHistoryColumn::Download, .width = 75 },
        { .column = ConnHistoryColumn::Upload, .width = 75 },
        { .column = ConnHistoryColumn::Sum, .width = 75 },
        { .column = ConnHistoryColumn::Time, .width = 150 },
        { .column = ConnHistoryColumn::Duration, .width = 80 },
    };
    static_assert(std::size(columnInfos) == int(ConnHistoryColumn::Count));

    auto header = m_connsView->horizontalHeader();

    for (const auto &info : columnInfos) {
        const int section = int(info.column);
        const bool isIcon = (info.width == 30);

        header->setSectionResizeMode(
                section, isIcon ? QHeaderView::Fixed : QHeaderView::Interactive);
        header->resizeSection(section, info.width);
        header->setSectionHidden(section, info.hidden);
    }

    header->setStretchLastSection(true);

    header->setSectionsMovable(true);
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(int(ConnHistoryColumn::Time), Qt::DescendingOrder);

    connect(header, &QHeaderView::sortIndicatorChanged, connsModel(), &ConnHistoryModel::sort);

    ControlUtil::setupHeaderMenu(header,
            [](int column) { return ConnHistoryModel::columnName(ConnHistoryColumn(column)); });
}

void ConnHistoryWindow::setupTrafView()
{
    m_trafView = createConnView(trafModel(), "trafView");

    connect(m_trafView, &TableView::doubleClicked, this, &ConnHistoryWindow::showTrafDetails);
}

void ConnHistoryWindow::setupTrafHeader()
{
    auto header = m_trafView->horizontalHeader();

    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setSectionResizeMode(int(TrafHistoryColumn::Direction), QHeaderView::Fixed);

    header->resizeSection(int(TrafHistoryColumn::Program), 260);
    header->resizeSection(int(TrafHistoryColumn::HostName), 260);
    header->resizeSection(int(TrafHistoryColumn::Port), 80);
    header->resizeSection(int(TrafHistoryColumn::Protocol), 60);
    header->resizeSection(int(TrafHistoryColumn::Direction), 30);
    header->resizeSection(int(TrafHistoryColumn::Download), 100);
    header->resizeSection(int(TrafHistoryColumn::Upload), 100);

    header->setStretchLastSection(true);

    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(int(TrafHistoryColumn::Sum), Qt::DescendingOrder);

    connect(header, &QHeaderView::sortIndicatorChanged, trafModel(), &TrafHistoryModel::sort);
}

void ConnHistoryWindow::setupTrafGraph()
{
    m_trafGraph = new TrafHistoryGraph(trafModel());
    m_trafGraph->setObjectName("trafGraph");
    m_trafGraph->setVisible(false);

    // Emitted by the model's reset too
    connect(m_trafView, &TableView::currentIndexChanged, m_trafGraph,
            [&](const QModelIndex &index) { m_trafGraph->setCurrentRow(index.row()); });
}

void ConnHistoryWindow::setupTrafSplitter()
{
    m_trafSplitter = new QSplitter(Qt::Vertical);
    m_trafSplitter->setChildrenCollapsible(false);
    m_trafSplitter->addWidget(m_trafView);
    m_trafSplitter->addWidget(m_trafGraph);
    m_trafSplitter->setStretchFactor(0, 1);
    m_trafSplitter->setSizes({ 400, 150 });
}

void ConnHistoryWindow::setupHintLabel()
{
    m_labelHint = ControlUtil::createLabel();
    m_labelHint->setObjectName("labelHint");
    m_labelHint->setAlignment(Qt::AlignCenter);
    m_labelHint->setWordWrap(true);
}

void ConnHistoryWindow::setupModel(HistoryModel *model, TableView *view)
{
    view->setScrollToRestoredRow(false);

    connect(model, &HistoryModel::rowsAboutToBeReloaded, view, &TableView::saveTopRow);
    connect(model, &HistoryModel::rowsReloaded, view, &TableView::restoreTopRow);

    connect(model, &HistoryModel::modelReset, this, &ConnHistoryWindow::updateDbOpened);
    connect(model, &HistoryModel::modelReset, this, &ConnHistoryWindow::updateTotals);

    connect(view, &TableView::currentIndexChanged, this, &ConnHistoryWindow::updateRowActions);
}

void ConnHistoryWindow::setupHeaderConnections()
{
    setupEditConnections();
    setupConnRowAction(m_actFilterHost,
            [&](const ConnRow & /*row*/) { m_filterArea->setHostName(currentHostName()); });
    setupConnRowAction(m_actShowConns, [&](const ConnRow &row) { showConns(row); });
    setupConnRowAction(m_actRemoveApp, [&](const ConnRow &row) {
        clearHistory(tr("Are you sure to remove the program's history?") + "\n\n" + row.appPath
                        + "\n\n" + tr("Its connections and hourly traffic will be removed."),
                [this, appPath = row.appPath] { ctrl()->clearAppHistory(appPath); });
    });
    connect(clearAllAction(), &QAction::triggered, this, [&] {
        clearHistory(tr("Are you sure to clear the history of all programs?") + "\n\n"
                        + tr("All connections and hourly traffic will be removed."),
                [&] { ctrl()->clearHistory(); });
    });
}

void ConnHistoryWindow::setupTotals()
{
    m_labelTotals = ControlUtil::createLabel();
    m_labelTotals->setObjectName("labelTotals");
}

void ConnHistoryWindow::setupCurrentRowChanged()
{
    updateTabActions();
    updateRowActions();

    connect(m_tabBar, &QTabBar::currentChanged, this, &ConnHistoryWindow::onTabChanged);
}

bool ConnHistoryWindow::isTrafTab() const
{
    return m_tabBar->currentIndex() == TabTraffic;
}

HistoryModel *ConnHistoryWindow::currentModel() const
{
    return isTrafTab() ? static_cast<HistoryModel *>(trafModel()) : connsModel();
}

TableView *ConnHistoryWindow::currentConnView() const
{
    return isTrafTab() ? m_trafView : m_connsView;
}

QWidget *ConnHistoryWindow::currentPage() const
{
    return isTrafTab() ? static_cast<QWidget *>(m_trafSplitter) : m_connsView;
}

const ConnRow &ConnHistoryWindow::currentConnRow() const
{
    const int row = currentConnView()->currentRow();

    if (isTrafTab()) {
        return trafModel()->trafRowAt(row);
    }

    return connsModel()->connRowAt(row);
}

QString ConnHistoryWindow::selectedRowsAsFilter() const
{
    return connsModel()->rowsAsFilter(m_connsView->selectedRows());
}

QString ConnHistoryWindow::currentHostName() const
{
    if (isTrafTab()) {
        const auto &trafRow = trafModel()->trafRowAt(m_trafView->currentRow());

        return trafModel()->isOtherHost(trafRow) ? QString() : trafRow.remoteHost;
    }

    const ConnRow &row = currentConnRow();

    return !row.remoteHost.isEmpty() ? row.remoteHost
                                     : NetFormatUtil::ipToText(row.remoteIp, row.isIPv6);
}

void ConnHistoryWindow::activateTab(bool isShown)
{
    connsModel()->setActive(isShown && !isTrafTab());
    trafModel()->setActive(isShown && isTrafTab());
}

void ConnHistoryWindow::onTabChanged()
{
    activateTab(isVisible());

    updateDbOpened();
    updateTotals();

    updateTabActions();
    updateRowActions();
    appInfoRow()->refresh();
}

void ConnHistoryWindow::setTrafGroup(TrafHistoryGroup group)
{
    trafModel()->setGroup(group);

    updateTrafGroup();
}

void ConnHistoryWindow::updateTrafGroup()
{
    m_comboTrafGroup->setCurrentIndex(int(trafModel()->group()));

    auto header = m_trafView->horizontalHeader();

    for (int column = 0; column < int(TrafHistoryColumn::Count); ++column) {
        header->setSectionHidden(column, !trafModel()->hasColumn(TrafHistoryColumn(column)));
    }

    // The restored header may be sorted by another group's column
    if (trafModel()->hasColumn(trafModel()->sortedColumn())) {
        header->setSortIndicator(int(trafModel()->sortedColumn()), trafModel()->sortOrder());
    } else {
        header->setSortIndicator(int(TrafHistoryColumn::Sum), Qt::DescendingOrder);
    }
}

void ConnHistoryWindow::onGraphToggled(bool checked)
{
    m_trafGraph->setVisible(checked);

    if (iniUser().connHistoryGraph() == checked)
        return;

    iniUser().setConnHistoryGraph(checked);

    confManager()->saveIniUser();
}

void ConnHistoryWindow::showTrafDetails()
{
    // The model's row cache changes by the filter
    const TrafHistoryRow row = trafModel()->trafRowAt(m_trafView->currentRow());
    if (row.isNull())
        return;

    // Without the other filter: it would leave the only row
    if (trafModel()->group() == TrafHistoryGroup::Programs) {
        filterConnApp(row);
        m_filterArea->resetHostName();
        setTrafGroup(TrafHistoryGroup::Hosts);
    } else if (trafModel()->group() == TrafHistoryGroup::Hosts && !trafModel()->isOtherHost(row)) {
        m_filterArea->setHostName(row.remoteHost);
        m_filterArea->resetApp();
        setTrafGroup(TrafHistoryGroup::Programs);
    }
}

void ConnHistoryWindow::showConns(const ConnRow &row)
{
    const QString hostName = currentHostName();

    if (trafModel()->group() == TrafHistoryGroup::Details) {
        m_filterArea->setInbound(row.inbound);
    }

    if (!row.appPath.isEmpty()) {
        filterConnApp(row);
    }

    if (!hostName.isEmpty()) {
        m_filterArea->setHostName(hostName);
    }

    m_tabBar->setCurrentIndex(TabConns);
}

void ConnHistoryWindow::setAppFilter(const App &app, const QString &appName)
{
    m_filterArea->setApp(app, appName);
}

void ConnHistoryWindow::clearHistory(const QString &confirmText, const std::function<void()> &clear)
{
    windowManager()->showConfirmBox(
            this,
            [this, clear] {
                clear();

                // A long period's traffic isn't reloaded by the history's change
                connsModel()->reload();
                trafModel()->reload();
            },
            confirmText);
}

void ConnHistoryWindow::updateFilter()
{
    ConnHistoryFilter filter = m_filterArea->filter();
    filter.text = editSearch()->text();

    connsModel()->setFilter(filter);

    filter.onlyOpened = false; // unknown for the traffic
    trafModel()->setFilter(filter);
}

void ConnHistoryWindow::updateTrafUnit()
{
    const auto trafUnit = TrafUnitType::TrafUnit(iniUser().connHistoryTrafUnit());

    connsModel()->setUnit(trafUnit);
    trafModel()->setUnit(trafUnit);
}

void ConnHistoryWindow::updateHistEnabled()
{
    ControlUtil::setFlagToolButton(m_btHistEnabled, ini().histEnabled(),
            tr("History of connections is enabled") + "\n\n"
                    + tr("It's written once a minute: a new connection appears in 1-2 minutes")
                    + "\n\n"
                    + tr("Connections opened before it was enabled are not collected till the "
                         "service's restart"),
            tr("History of connections is not collected"));

    updateDbOpened();
}

void ConnHistoryWindow::updateDbOpened()
{
    const bool isDbOpened = connsModel()->isDbOpened();

    clearAllAction()->setEnabled(isDbOpened);
    m_btRefresh->setEnabled(isDbOpened);
    m_labelTotals->setVisible(isDbOpened);

    updateHint();

    m_stack->setCurrentWidget(isDbOpened ? currentPage() : m_labelHint);
}

void ConnHistoryWindow::updateHint()
{
    m_labelHint->setText(ini().histEnabled()
                    ? tr("No history yet: the first connections appear in 1-2 minutes.") + "\n\n"
                            + tr("If they don't, the history's file can't be opened: see the log.")
                    : tr("History of connections is not collected.") + "\n\n"
                            + tr("Enable it by the button in the window's header or in the "
                                 "Options' "
                                 "Statistics page."));
}

void ConnHistoryWindow::updateTotals()
{
    TrafUnitType unitType;
    unitType.setUnit(currentModel()->unit());

    const auto trafText = [&](TrafHistoryColumn column, qint64 bytes) {
        return TrafHistoryModel::columnName(column) + ": " + unitType.formatTrafUnit(bytes);
    };

    const auto &bytes = currentModel()->totalBytes();

    const QStringList texts = { totalsCountText(),
        trafText(TrafHistoryColumn::Download, bytes.inBytes),
        trafText(TrafHistoryColumn::Upload, bytes.outBytes),
        trafText(TrafHistoryColumn::Sum, bytes.sum()) };

    m_labelTotals->setText(texts.join("   "));
    m_labelTotals->setToolTip(totalsToolTip());
}

QString ConnHistoryWindow::totalsCountText() const
{
    const int rowCount = currentModel()->rowCount();
    const int totalCount = currentModel()->totalCount();

    const QString rowCountText = locale().toString(rowCount);

    if (rowCount == totalCount) {
        return tr("Shown: %1").arg(rowCountText);
    }

    if (totalCount < 0) {
        return tr("Shown: first %1").arg(rowCountText);
    }

    return tr("Shown: %1 of %2").arg(rowCountText, locale().toString(totalCount));
}

QString ConnHistoryWindow::totalsToolTip() const
{
    const QString trafText = isTrafTab()
            ? tr("Traffic of the period, from the start of its first hour")
            : tr("Traffic of the whole connections, not only of the period");

    return trafText + "\n\n"
            + tr("At most %1 first rows are shown by the sort")
                      .arg(locale().toString(HistoryModel::maxRowCount));
}

void ConnHistoryWindow::updateRowActions()
{
    const ConnRow &row = currentConnRow();

    const bool rowSelected = !row.isNull();
    const bool appSelected = rowSelected && !row.appPath.isEmpty();
    const bool otherHost = isTrafTab() && rowSelected
            && trafModel()->isOtherHost(trafModel()->trafRowAt(m_trafView->currentRow()));

    setRowActionsEnabled(rowSelected, appSelected);

    m_actFilterHost->setEnabled(rowSelected && !currentHostName().isEmpty());
    m_actShowConns->setEnabled(rowSelected && !otherHost);
    m_actRemoveApp->setEnabled(appSelected);
}

void ConnHistoryWindow::updateTabActions()
{
    setConnActionsVisible(!isTrafTab());
    m_actShowConns->setVisible(isTrafTab());

    m_filterArea->setOnlyOpenedEnabled(!isTrafTab());
    m_trafOptionsRow->setVisible(isTrafTab());
}
