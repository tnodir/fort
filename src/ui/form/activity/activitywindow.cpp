#include "activitywindow.h"

#include <QCheckBox>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include <appinfo/appinfocache.h>
#include <conf/confmanager.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/menuutil.h>
#include <form/controls/searchfield.h>
#include <form/controls/treeview.h>
#include <form/opt/pages/optmainpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/activitytreemodel.h>
#include <user/iniuser.h>
#include <util/conf/conn.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>
#include <util/osutil.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "activitycontroller.h"
#include "activitygraph.h"

using namespace Fort;

namespace {

inline constexpr int ACTIVITY_HEADER_VERSION = 5;

// The check box of an IniUser's flag: saves the flag on its toggle, then applies it
QCheckBox *createIniUserCheckBox(bool checked, void (IniUser::*setIniFlag)(bool),
        const std::function<void(bool checked)> &onToggled)
{
    return ControlUtil::createCheckBox(checked, [=](bool v) {
        (iniUser().*setIniFlag)(v);
        confManager()->saveIniUser();

        onToggled(v);
    });
}

}

ActivityWindow::ActivityWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new ActivityController(this)), m_model(new ActivityTreeModel(this))
{
    setupUi();
    setupController();

    setupFormWindow(iniUser());
}

QString ActivityWindow::iniGroup() const
{
    return IniUser::activityWindowGroup();
}

void ActivityWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    iniUser.setActivityHeader(m_treeView->header()->saveState());
    iniUser.setActivityHeaderVersion(ACTIVITY_HEADER_VERSION);

    iniUser.setActivityGraphSplit(m_splitter->saveState());

    confManager()->saveIniUser();
}

void ActivityWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(1000, 600));

    if (iniUser.activityHeaderVersion() == ACTIVITY_HEADER_VERSION) {
        m_treeView->header()->restoreState(iniUser.activityHeader());
    }

    m_btGraph->setChecked(iniUser.activityGraph());

    m_splitter->restoreState(iniUser.activityGraphSplit());
}

void ActivityWindow::showEvent(QShowEvent *event)
{
    FormWindow::showEvent(event);

    m_model->setActive(true);
}

void ActivityWindow::hideEvent(QHideEvent *event)
{
    FormWindow::hideEvent(event);

    m_model->setActive(false);
}

void ActivityWindow::setupController()
{
    connect(ctrl(), &ActivityController::retranslateUi, this, &ActivityWindow::retranslateUi);

    emit ctrl()->retranslateUi();
}

void ActivityWindow::retranslateUi()
{
    this->unsetLocale();

    m_cbGroupByApps->setText(tr("Group by Programs"));
    m_cbAllProcs->setText(tr("All Processes"));
    m_cbExpandAll->setText(tr("Expand All"));
    m_btGraph->setToolTip(tr("Graph"));

    m_actAddProgram->setText(tr("Add Program"));
    m_actCopyAsFilter->setText(tr("Copy as Filter"));
    m_actLookupIp->setText(tr("Lookup IP"));
    m_actFilterSim->setText(tr("Filter Simulator"));
    m_actFind->setText(tr("Find"));

    m_graph->retranslateUi();
    m_appInfoRow->retranslateUi();

    m_model->refreshTexts();

    this->setWindowTitle(tr("Activity"));
}

void ActivityWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Tree
    setupTreeActivity();
    setupTreeActivityExpand();
    setupTreeActivityMenu();
    setupTreeActivityHeader();

    // Graph
    setupGraph();

    // Splitter
    setupSplitter();

    // App Info Row
    setupAppInfoRow();

    // Actions on the tree's current changed
    setupTreeActivityChanged();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_splitter, 1);
    layout->addWidget(m_appInfoRow);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 300);
}

QLayout *ActivityWindow::setupHeader()
{
    // Search
    setupEditSearch();

    // Group by Programs
    setupGroupByApps();

    // All Processes
    setupAllProcs();

    // Expand All
    setupExpandAll();

    // Graph
    setupGraphButton();

    // Header buttons
    m_headerButtons = new HeaderButtons(OptMainPage::TabStatistics);
    m_headerButtons->setSeparatorVisible(true);

    return ControlUtil::createHLayoutByWidgets({ m_editSearch, /*stretch*/ nullptr, m_cbGroupByApps,
            m_cbAllProcs, m_cbExpandAll, m_btGraph, m_headerButtons });
}

void ActivityWindow::setupEditSearch()
{
    m_editSearch = ControlUtil::createSearchEdit(
            [&](const QString &text) { m_model->setTextFilter(text); });

    connect(this, &ActivityWindow::aboutToShow, m_editSearch, qOverload<>(&QWidget::setFocus));
}

void ActivityWindow::setupGroupByApps()
{
    m_model->setGroupByApps(iniUser().activityGroupByApps());

    m_cbGroupByApps =
            createIniUserCheckBox(m_model->groupByApps(), &IniUser::setActivityGroupByApps,
                    [&](bool checked) { m_model->setGroupByApps(checked); });
    m_cbGroupByApps->setObjectName("cbGroupByApps");
}

void ActivityWindow::setupAllProcs()
{
    m_model->setAllProcs(iniUser().activityAllProcs());

    m_cbAllProcs = createIniUserCheckBox(m_model->allProcs(), &IniUser::setActivityAllProcs,
            [&](bool checked) { m_model->setAllProcs(checked); });
    m_cbAllProcs->setObjectName("cbAllProcs");
}

void ActivityWindow::setupExpandAll()
{
    m_cbExpandAll =
            createIniUserCheckBox(iniUser().activityExpandAll(), &IniUser::setActivityExpandAll,
                    [&](bool /*checked*/) { updateTreeActivityExpanded(); });
    m_cbExpandAll->setObjectName("cbExpandAll");
}

void ActivityWindow::setupGraphButton()
{
    m_btGraph = ControlUtil::createIconToolButton(":/icons/table_chart.png");
    m_btGraph->setObjectName("btGraph");
    m_btGraph->setCheckable(true);

    connect(m_btGraph, &QToolButton::toggled, this, &ActivityWindow::onGraphToggled);
}

void ActivityWindow::setupTreeActivity()
{
    m_treeView = new TreeView();
    m_treeView->setObjectName("treeView");
    m_treeView->setAlternatingRowColors(true);
    m_treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);

    // Before the selection model's own connection by setModel()
    connect(m_model, &QAbstractItemModel::rowsAboutToBeRemoved, this,
            &ActivityWindow::leaveRemovedRows);

    m_treeView->setModel(m_model);

    // The rows are sorted on the header's click only
    m_treeView->header()->setSortIndicator(int(ActivityColumn::Program), Qt::AscendingOrder);
    m_treeView->setSortingEnabled(true);
}

void ActivityWindow::setupTreeActivityExpand()
{
    // The rows are inserted one by one: a new Program is expanded before its processes come
    connect(m_model, &QAbstractItemModel::rowsInserted, this,
            [&](const QModelIndex &parent, int first, int last) {
                if (!m_cbExpandAll->isChecked())
                    return;

                for (int row = first; row <= last; ++row) {
                    const QModelIndex index = m_model->index(row, 0, parent);

                    if (!ActivityTreeModel::isFlowIndex(index)) {
                        m_treeView->expand(index);
                    }
                }
            });

    connect(m_model, &QAbstractItemModel::modelReset, this, [&] {
        if (m_cbExpandAll->isChecked()) {
            m_treeView->expandAll();
        }
    });
}

void ActivityWindow::setupTreeActivityMenu()
{
    auto menu = MenuUtil::createMenu(this);

    m_actAddProgram = menu->addAction(IconCache::icon(":/icons/application.png"), QString());
    m_actAddProgram->setObjectName("actAddProgram");
    m_actAddProgram->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    menu->addSeparator();

    m_actCopyAsFilter = menu->addAction(IconCache::icon(":/icons/script.png"), QString());
    m_actCopyAsFilter->setObjectName("actCopyAsFilter");
    m_actCopyAsFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_C);

    m_actLookupIp = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actLookupIp->setObjectName("actLookupIp");
    m_actLookupIp->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_L);

    m_actFilterSim = menu->addAction(IconCache::icon(":/icons/filter.png"), QString());
    m_actFilterSim->setObjectName("actFilterSim");

    menu->addSeparator();

    m_actFind = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actFind->setObjectName("actFind");
    m_actFind->setShortcut(QKeySequence::Find);

    m_treeView->setMenu(menu);

    setupTreeActivityMenuConnections();
}

void ActivityWindow::setupTreeActivityMenuConnections()
{
    connect(m_actAddProgram, &QAction::triggered, this, [&] {
        const auto procRow = ActivityTreeModel::procRowAt(m_treeView->currentIndex());

        if (!procRow.path.isEmpty()) {
            windowManager()->openProgramEditForm(procRow.path, procRow.appId, this);
        }
    });
    connect(m_actCopyAsFilter, &QAction::triggered, this, [&] {
        const auto text = ActivityTreeModel::flowsAsFilter(m_treeView->selectedRows());

        GuiUtil::setClipboardData(text);
    });
    setupFlowAction(m_actLookupIp, [](const Conn &conn) {
        OsUtil::openIpLocationUrl(NetFormatUtil::ipToText(conn.remoteIp, conn.isIPv6));
    });
    setupFlowAction(m_actFilterSim,
            [](const Conn &conn) { windowManager()->showFilterSimWindowConn(conn); });
    ControlUtil::setupFindAction(m_actFind, m_editSearch);
}

void ActivityWindow::setupFlowAction(
        QAction *action, const std::function<void(const Conn &conn)> &func)
{
    connect(action, &QAction::triggered, this, [this, func] {
        const QModelIndex index = m_treeView->currentIndex();

        if (ActivityTreeModel::isConnIndex(index)) {
            func(ActivityTreeModel::flowConnAt(index));
        }
    });
}

void ActivityWindow::setupTreeActivityHeader()
{
    auto header = m_treeView->header();

    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(true);

    constexpr int columnWidths[] = { 360, 50, 50, 40, 100, 60, 120, 60, 160, 30, 30, 30, 90, 90, 90,
        90, 40, 140 };
    static_assert(std::size(columnWidths) == int(ActivityColumn::Count));

    for (int i = 0; i < int(ActivityColumn::Count); ++i) {
        header->resizeSection(i, columnWidths[i]);
    }

    header->setSectionResizeMode(int(ActivityColumn::Country), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ActivityColumn::Direction), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ActivityColumn::Reason), QHeaderView::Fixed);

    // Hidden columns
    constexpr ActivityColumn hiddenColumns[] = {
        ActivityColumn::ProcessId,
        ActivityColumn::Protocol,
        ActivityColumn::LocalAddress,
        ActivityColumn::LocalPort,
        ActivityColumn::RemoteAddress,
        ActivityColumn::RemotePort,
        ActivityColumn::HostName,
        ActivityColumn::Direction,
        ActivityColumn::Reason,
    };

    for (const ActivityColumn column : hiddenColumns) {
        header->setSectionHidden(int(column), /*hide=*/true);
    }

    ControlUtil::setupHeaderMenu(header,
            [](int column) { return ActivityTreeModel::columnName(ActivityColumn(column)); });
}

void ActivityWindow::setupGraph()
{
    m_graph = new ActivityGraph(m_model);
    m_graph->setObjectName("graph");
    m_graph->setVisible(false);

    connect(m_treeView, &TreeView::currentIndexChanged, m_graph, &ActivityGraph::setCurrentIndex);
}

void ActivityWindow::setupSplitter()
{
    m_splitter = new QSplitter(Qt::Vertical);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_treeView);
    m_splitter->addWidget(m_graph);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setSizes({ 400, 150 });
}

void ActivityWindow::setupAppInfoRow()
{
    m_appInfoRow = new AppInfoRow();
    m_appInfoRow->setObjectName("appInfoRow");

    const auto refreshAppInfoVersion = [&] {
        const auto procRow = ActivityTreeModel::procRowAt(m_treeView->currentIndex());

        m_appInfoRow->refreshAppInfoVersion(procRow.path, appInfoCache());
    };

    refreshAppInfoVersion();

    connect(m_treeView, &TreeView::currentIndexChanged, this, refreshAppInfoVersion);
    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, refreshAppInfoVersion);
}

void ActivityWindow::setupTreeActivityChanged()
{
    const auto refreshTreeActivityChanged = [&] {
        const QModelIndex index = m_treeView->currentIndex();
        const bool connSelected = ActivityTreeModel::isConnIndex(index);

        m_actAddProgram->setEnabled(index.isValid());
        m_actCopyAsFilter->setEnabled(connSelected);
        m_actLookupIp->setEnabled(connSelected);
        m_actFilterSim->setEnabled(connSelected);
        m_appInfoRow->setVisible(index.isValid());
    };

    refreshTreeActivityChanged();

    connect(m_treeView, &TreeView::currentIndexChanged, this, refreshTreeActivityChanged);
}

void ActivityWindow::updateTreeActivityExpanded()
{
    if (m_cbExpandAll->isChecked()) {
        m_treeView->expandAll();
    } else {
        m_treeView->collapseAll();
    }
}

void ActivityWindow::onGraphToggled(bool checked)
{
    m_model->setHistoryEnabled(checked);

    m_graph->setVisible(checked);

    if (iniUser().activityGraph() == checked)
        return;

    iniUser().setActivityGraph(checked);

    confManager()->saveIniUser();
}

void ActivityWindow::leaveRemovedRows(const QModelIndex &parent, int first, int last)
{
    auto selectionModel = m_treeView->selectionModel();

    const QModelIndex index = selectionModel->currentIndex();
    if (!index.isValid() || index.parent() != parent)
        return;

    if (index.row() < first || index.row() > last)
        return;

    if (!parent.isValid()) {
        selectionModel->clearCurrentIndex();
        return;
    }

    // Keep the other selected rows
    const bool hasOthers = (selectionModel->selectedRows().size() > 1);

    // Else the view scrolls to the new current cell, expanding its parents
    const bool isAutoScroll = m_treeView->hasAutoScroll();
    m_treeView->setAutoScroll(false);

    // Keep the current column: the keyboard's navigation goes on in it
    selectionModel->setCurrentIndex(parent.siblingAtColumn(index.column()),
            hasOthers ? QItemSelectionModel::NoUpdate
                      : (QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows));

    m_treeView->setAutoScroll(isAutoScroll);
}
