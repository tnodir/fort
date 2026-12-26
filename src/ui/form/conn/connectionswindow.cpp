#include "connectionswindow.h"

#include <QCheckBox>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confappmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/searchfield.h>
#include <form/controls/tableview.h>
#include <form/opt/pages/optmainpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connsearchmodel.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>

#include "connectionscontroller.h"
#include "connfilterarea.h"

using namespace Fort;

namespace {

inline constexpr auto iconSize = QSize(16, 16);

}

ConnectionsWindow::ConnectionsWindow(QWidget *parent) :
    ConnectionsWindow(new ConnSearchModel(), parent, {})
{
    setupGroupFilterConnections();

    initialize();

    setupFormWindow(iniUser());
}

ConnectionsWindow::ConnectionsWindow(
        ConnSearchModel *connListModel, QWidget *parent, Qt::WindowFlags f) :
    ConnBaseWindow(parent, f),
    m_ctrl(new ConnectionsController(this)),
    m_connListModel(connListModel)
{
    connListModel->setParent(this);

    setupUi();

    setupController();
}

QString ConnectionsWindow::iniGroup() const
{
    return IniUser::connWindowGroup();
}

void ConnectionsWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();
    const auto group = iniGroup();

    saveIniWindowGeometry();

    auto header = m_connListView->horizontalHeader();
    iniUser.setWindowConnListHeader(group, header->saveState());
    iniUser.setWindowConnListHeaderVersion(group, connListHeaderVersion);

    confManager()->saveIniUser();
}

void ConnectionsWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(800, 600));
    restoreIniConnListHeader();
}

void ConnectionsWindow::initialize()
{
    // By the variant's ini group
    restoreIniAutoScroll();

    connListModel()->initialize();

    emit ctrl()->retranslateUi();
}

void ConnectionsWindow::restoreIniConnListHeader()
{
    const auto &iniUser = Fort::iniUser();
    const auto group = iniGroup();

    if (iniUser.windowConnListHeaderVersion(group) == connListHeaderVersion) {
        auto header = m_connListView->horizontalHeader();
        header->restoreState(iniUser.windowConnListHeader(group));
    }
}

void ConnectionsWindow::hideEditing()
{
    for (auto w : m_editWidgets) {
        w->hide();
    }

    addProgramAction()->setVisible(false);
    filterAppAction()->setVisible(false);
    m_actRemoveConns->setVisible(false);
    m_actRemoveConnsTill->setVisible(false);
    m_actRemoveAppConns->setVisible(false);

    disconnect(m_connListView, &TableView::doubleClicked, addProgramAction(), &QAction::trigger);
}

void ConnectionsWindow::hideGroupFilter()
{
    m_filterArea->hideGroupFilter();
}

void ConnectionsWindow::hideClearAll()
{
    for (auto w : m_clearAllWidgets) {
        w->hide();
    }

    clearAllAction()->setVisible(false);
}

void ConnectionsWindow::hideFilter()
{
    m_filterArea->hide();

    filterAppAction()->setVisible(false);
}

void ConnectionsWindow::hideAutoScroll()
{
    m_cbAutoScroll->hide();
}

void ConnectionsWindow::hideLogConnIcons()
{
    m_logConnIcons->hide();
}

void ConnectionsWindow::disableLogConnButtons()
{
    m_btLogAllowedConn->setEnabled(false);
    m_btLogBlockedConn->setEnabled(false);
}

bool ConnectionsWindow::logAllowedConn() const
{
    return conf().logAllowedConn();
}

bool ConnectionsWindow::logBlockedConn() const
{
    return conf().logBlockedConn();
}

void ConnectionsWindow::updateLogConnIcons()
{
    ControlUtil::setFlagToolButton(m_btLogAllowedConn, logAllowedConn(),
            tr("Allowed connections are collected"), tr("Allowed connections are not collected"));
    ControlUtil::setFlagToolButton(m_btLogBlockedConn, logBlockedConn(),
            tr("Blocked connections are collected"), tr("Blocked connections are not collected"));

    m_iconLogAlertedConn->setVisible(conf().logAlertedConn());
}

void ConnectionsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Connections"));
}

void ConnectionsWindow::saveLogConnFlags()
{
    conf().setLogAllowedConn(m_btLogAllowedConn->isChecked());
    conf().setLogBlockedConn(m_btLogBlockedConn->isChecked());

    confManager()->saveFlags();
}

void ConnectionsWindow::setupController()
{
    connect(ctrl(), &ConnectionsController::retranslateUi, this, &ConnectionsWindow::retranslateUi);

    connect(confManager(), &ConfManager::confChanged, this, &ConnectionsWindow::updateLogConnIcons);
}

void ConnectionsWindow::retranslateUi()
{
    this->unsetLocale();

    retranslateEditMenu();
    m_actRemoveConns->setText(tr("Remove"));
    m_actRemoveConnsTill->setText(tr("Remove Till This Row"));
    m_actRemoveAppConns->setText(tr("Remove Program's Connections"));

    m_btClearAll->setText(clearAllAction()->text());

    m_filterArea->retranslateUi();
    updateConnsCount();

    m_cbAutoScroll->setText(tr("Auto scroll"));

    updateLogConnIcons();
    m_iconLogAlertedConn->setToolTip(
            tr("Only the connections of alerted programs or marked by the Alert action are "
               "collected"));

    connListModel()->refreshTexts();

    appInfoRow()->retranslateUi();

    retranslateWindowTitle();
}

void ConnectionsWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Table
    setupTableConnList();
    setupTableConnListHeader();

    setupHeaderConnections();

    // App Info Row
    setupAppInfoRow({ m_connListView });

    // Actions on conns table's current changed
    setupTableConnsChanged();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_connListView, 1);
    layout->addWidget(appInfoRow());

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 400);
}

QLayout *ConnectionsWindow::setupHeader()
{
    auto layout = new QHBoxLayout();

    // Edit Menu
    setupEditMenu();

    // Toolbar buttons
    m_btClearAll = ControlUtil::createFlatToolButton(":/icons/broom.png");
    m_btClearAll->setObjectName("btClearAll");

    connect(m_btClearAll, &QAbstractButton::clicked, clearAllAction(), &QAction::trigger);

    // Search
    setupEditSearch([&](const QString &text) { connListModel()->setTextFilter(text); });

    // Filter
    setupFilter();

    // Connections Count
    setupConnsCount();

    // Auto Scroll
    setupAutoScroll();

    // Collected Connections
    setupLogConnIcons();

    // Header buttons
    m_headerButtons = new HeaderButtons(OptMainPage::TabStatistics);
    m_headerButtons->setSeparatorVisible(true);

    const auto editSeparator = ControlUtil::createVSeparator();
    const auto clearAllSeparator = ControlUtil::createVSeparator();
    const auto connsCountSeparator = ControlUtil::createVSeparator();

    m_editWidgets = { editButton(), editSeparator };
    m_clearAllWidgets = { m_btClearAll, clearAllSeparator };

    layout->addWidget(editButton());
    layout->addWidget(editSeparator);
    layout->addWidget(m_btClearAll);
    layout->addWidget(clearAllSeparator);
    layout->addWidget(editSearch());
    layout->addWidget(m_filterArea);
    layout->addWidget(connsCountSeparator);
    layout->addWidget(m_labelConnsCount);
    layout->addStretch();
    layout->addWidget(m_cbAutoScroll);
    layout->addWidget(m_logConnIcons);
    layout->addWidget(m_headerButtons);

    m_headerLayout = layout;

    return layout;
}

void ConnectionsWindow::setupRemoveActions(QMenu *menu)
{
    m_actRemoveConns = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveConns->setObjectName("actRemoveConns");
    m_actRemoveConns->setShortcut(Qt::Key_Delete);

    m_actRemoveConnsTill = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveConnsTill->setObjectName("actRemoveConnsTill");

    m_actRemoveAppConns = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveAppConns->setObjectName("actRemoveAppConns");
}

void ConnectionsWindow::setupHeaderConnections()
{
    setupEditConnections();
    connect(m_actRemoveConns, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this, [&] { deleteSelectedConns(); },
                tr("Are you sure to remove the selected connections?"));
    });
    connect(m_actRemoveConnsTill, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this, [&] { deleteConnsTill(connListCurrentIndex()); },
                tr("Are you sure to remove connections till this row?"));
    });
    setupConnRowAction(m_actRemoveAppConns, [&](const ConnRow &connRow) {
        windowManager()->showConfirmBox(
                this,
                [this, confAppId = connRow.confAppId, appPath = connRow.appPath] {
                    ctrl()->deleteAppConns(confAppId, appPath);
                },
                tr("Are you sure to remove all connections of the program?"));
    });
    connect(clearAllAction(), &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(this, [&] { clearConns(); }, clearConnsConfirmText());
    });
}

void ConnectionsWindow::setupFilter()
{
    m_filterArea = new ConnFilterArea();
    m_filterArea->setObjectName("filterArea");

    connect(m_filterArea, &ConnFilterArea::connsLimitChanged, this,
            [&] { connListModel()->setConnsLimit(m_filterArea->connsLimit()); });
    connect(m_filterArea, &ConnFilterArea::filterChanged, this,
            [&] { connListModel()->setConnFilter(m_filterArea->filter()); });
}

void ConnectionsWindow::setupGroupFilterConnections() const
{
    connect(confAppManager(), &ConfAppManager::appsChanged, connListModel(),
            &ConnSearchModel::refreshAppGroups);
    connect(confAppManager(), &ConfAppManager::appUpdated, connListModel(),
            &ConnSearchModel::refreshAppGroups);
    connect(confGroupManager(), &ConfGroupManager::groupRemoved, connListModel(),
            &ConnSearchModel::refreshAppGroups);
}

void ConnectionsWindow::setupConnsCount()
{
    m_labelConnsCount = ControlUtil::createLabel();
    m_labelConnsCount->setObjectName("labelConnsCount");

    connect(connListModel(), &QAbstractItemModel::modelReset, this,
            &ConnectionsWindow::updateConnsCount);
    connect(connListModel(), &QAbstractItemModel::rowsInserted, this,
            &ConnectionsWindow::updateConnsCount);
    connect(connListModel(), &QAbstractItemModel::rowsRemoved, this,
            &ConnectionsWindow::updateConnsCount);
    connect(connListModel(), &ConnSearchModel::scanningChanged, this,
            &ConnectionsWindow::updateConnsCount);
}

void ConnectionsWindow::updateConnsCount()
{
    const int count = connListModel()->rowCount();

    m_labelConnsCount->setText(connListModel()->isScanning()
                    ? tr("Shown: %1, searching…").arg(count)
                    : tr("Shown: %1").arg(count));
    m_labelConnsCount->setToolTip(connListModel()->isFoundConnsMax()
                    ? tr("Only the last %1 found connections are shown")
                              .arg(ConnSearchModel::foundConnsMax)
                    : tr("Shown connections"));
}

void ConnectionsWindow::setupAutoScroll()
{
    m_cbAutoScroll = ControlUtil::createCheckBox(/*checked=*/false, [&](bool checked) {
        iniUser().setWindowAutoScroll(iniGroup(), checked);
        confManager()->saveIniUser();

        updateAutoScroll();
    });
    m_cbAutoScroll->setObjectName("cbAutoScroll");
}

void ConnectionsWindow::setupLogConnIcons()
{
    m_btLogAllowedConn = ControlUtil::createFlagToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
            [&] { saveLogConnFlags(); });
    m_btLogAllowedConn->setObjectName("btLogAllowedConn");

    m_btLogBlockedConn = ControlUtil::createFlagToolButton(
            ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK),
            [&] { saveLogConnFlags(); });
    m_btLogBlockedConn->setObjectName("btLogBlockedConn");

    m_iconLogAlertedConn = ControlUtil::createIconLabel(":/icons/error.png", iconSize);

    // The separator from the Auto scroll is hidden with the icons
    auto layout = ControlUtil::createHLayoutByWidgets(
            { ControlUtil::createVSeparator(), m_btLogAllowedConn, m_btLogBlockedConn,
                    m_iconLogAlertedConn },
            /*margin=*/0);

    m_logConnIcons = ControlUtil::wrapToWidget(layout);
}

void ConnectionsWindow::setupTableConnList()
{
    m_connListView = createConnView(connListModel(), "connListView");

    connect(m_connListView, &TableView::doubleClicked, addProgramAction(), &QAction::trigger);
}

void ConnectionsWindow::setupTableConnListHeader()
{
    auto header = m_connListView->horizontalHeader();

    header->setSectionResizeMode(int(ConnListColumn::Program), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::FileName), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::FilePath), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::ProcessId), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::Protocol), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::LocalHostName), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::LocalIp), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::LocalPort), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::RemoteHostName), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::RemoteIp), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::RemotePort), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ConnListColumn::Country), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ConnListColumn::Direction), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ConnListColumn::Action), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ConnListColumn::Reason), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ConnListColumn::Time), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(ConnListColumn::Program), 300);
    header->resizeSection(int(ConnListColumn::FileName), 140);
    header->resizeSection(int(ConnListColumn::FilePath), 300);
    header->resizeSection(int(ConnListColumn::ProcessId), 60);
    header->resizeSection(int(ConnListColumn::Protocol), 60);
    header->resizeSection(int(ConnListColumn::LocalHostName), 140);
    header->resizeSection(int(ConnListColumn::LocalIp), 100);
    header->resizeSection(int(ConnListColumn::LocalPort), 80);
    header->resizeSection(int(ConnListColumn::RemoteHostName), 140);
    header->resizeSection(int(ConnListColumn::RemoteIp), 100);
    header->resizeSection(int(ConnListColumn::RemotePort), 80);
    header->resizeSection(int(ConnListColumn::Country), 30);
    header->resizeSection(int(ConnListColumn::Direction), 30);
    header->resizeSection(int(ConnListColumn::Action), 30);
    header->resizeSection(int(ConnListColumn::Reason), 30);
    header->resizeSection(int(ConnListColumn::Time), 140);

    // Hidden columns
    header->setSectionHidden(int(ConnListColumn::FileName), /*hide=*/true);
    header->setSectionHidden(int(ConnListColumn::FilePath), /*hide=*/true);
    header->setSectionHidden(int(ConnListColumn::LocalIp), /*hide=*/true);
    header->setSectionHidden(int(ConnListColumn::RemoteIp), /*hide=*/true);

    header->setSectionsMovable(true);
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(int(ConnListColumn::Time), Qt::DescendingOrder);

    connect(header, &QHeaderView::sortIndicatorChanged, connListModel(), &ConnSearchModel::sort);

    ControlUtil::setupHeaderMenu(
            header, [](int column) { return ConnListModel::columnName(ConnListColumn(column)); });
}

void ConnectionsWindow::setupTableConnsChanged()
{
    const auto refreshTableConnsChanged = [&] {
        const int connIndex = connListCurrentIndex();
        const bool connSelected = (connIndex >= 0);

        setRowActionsEnabled(connSelected, /*appSelected=*/connSelected);

        /* Removing till the row would remove the filtered out or other sorted connections too */
        const bool canRemoveTill =
                !(connListModel()->isFiltering() || connListModel()->isSorting());

        m_actRemoveConns->setEnabled(connSelected);
        m_actRemoveConnsTill->setEnabled(connSelected && canRemoveTill);
        m_actRemoveAppConns->setEnabled(connSelected);
    };

    refreshTableConnsChanged();

    connect(m_connListView, &TableView::currentIndexChanged, this, refreshTableConnsChanged);
}

void ConnectionsWindow::setAppFilter(const App &app, const QString &appName)
{
    m_filterArea->setApp(app, appName);
}

void ConnectionsWindow::doAutoScroll()
{
    if (connListModel()->isAscendingOrder()) {
        m_connListView->scrollToBottom();
    } else {
        m_connListView->scrollToTop();
    }
}

void ConnectionsWindow::saveTopRow()
{
    m_topRowIndex = m_connListView->indexAt(QPoint(0, 0));

    if (!m_topRowIndex.isValid())
        return;

    m_topRowOffset = m_connListView->scrollOffset(m_topRowIndex.row());
}

void ConnectionsWindow::restoreTopRow()
{
    if (!m_topRowIndex.isValid())
        return;

    m_connListView->setScrollOffset(m_topRowIndex.row(), m_topRowOffset);
}

void ConnectionsWindow::restoreIniAutoScroll()
{
    {
        const QSignalBlocker autoScrollBlocker(m_cbAutoScroll);

        m_cbAutoScroll->setChecked(iniUser().windowAutoScroll(iniGroup()));
    }

    updateAutoScroll();
}

void ConnectionsWindow::updateAutoScroll()
{
    for (const auto &c : std::as_const(m_scrollConnections)) {
        disconnect(c);
    }

    const bool isAutoScroll = m_cbAutoScroll->isChecked();

    m_connListView->setScrollToRestoredRow(isAutoScroll);

    if (isAutoScroll) {
        setupAutoScrollConnections();
    } else {
        setupKeepScrollConnections();
    }
}

void ConnectionsWindow::setupAutoScrollConnections()
{
    m_scrollConnections = {
        connect(connListModel(), &QAbstractItemModel::rowsInserted, this,
                &ConnectionsWindow::doAutoScroll),
        connect(connListModel(), &QAbstractItemModel::modelReset, this,
                &ConnectionsWindow::doAutoScroll),
        // After the selection's restoring, which scrolls to the current row
        connect(connListModel(), &ConnSearchModel::rowsLoaded, this,
                &ConnectionsWindow::doAutoScroll),
    };

    doAutoScroll();
}

void ConnectionsWindow::setupKeepScrollConnections()
{
    /* Keep the visible rows in place, when rows are inserted or removed above them */
    m_scrollConnections = {
        connect(connListModel(), &QAbstractItemModel::rowsAboutToBeInserted, this,
                &ConnectionsWindow::saveTopRow),
        connect(connListModel(), &QAbstractItemModel::rowsInserted, this,
                &ConnectionsWindow::restoreTopRow),
        connect(connListModel(), &QAbstractItemModel::rowsAboutToBeRemoved, this,
                &ConnectionsWindow::saveTopRow),
        connect(connListModel(), &QAbstractItemModel::rowsRemoved, this,
                &ConnectionsWindow::restoreTopRow),
    };
}

void ConnectionsWindow::deleteSelectedConns()
{
    const auto rows = m_connListView->selectedRows();

    ctrl()->deleteConns(connListModel()->idsByRows(rows));
}

void ConnectionsWindow::deleteConnsTill(int row)
{
    const auto &connRow = connListModel()->connRowAt(row);
    if (connRow.isNull())
        return;

    ctrl()->deleteConn(connRow.connId);
}

QString ConnectionsWindow::clearAllConfirmText() const
{
    return tr("Are you sure to remove all connections?");
}

void ConnectionsWindow::clearAllConns()
{
    ctrl()->deleteConn();
}

QString ConnectionsWindow::clearConnsConfirmText() const
{
    if (!connListModel()->isFiltering()) {
        return clearAllConfirmText();
    }

    return tr("Are you sure to remove the found connections?") + '\n'
            + tr("Only the last connections are searched: older ones may be found after that.");
}

void ConnectionsWindow::clearConns()
{
    /* The found connections only */
    if (connListModel()->isFiltering()) {
        ctrl()->deleteConns(connListModel()->connIds());
    } else {
        clearAllConns();
    }
}

int ConnectionsWindow::connListCurrentIndex() const
{
    return m_connListView->currentRow();
}

const ConnRow &ConnectionsWindow::currentConnRow() const
{
    return connListModel()->connRowAt(connListCurrentIndex());
}

QString ConnectionsWindow::selectedRowsAsFilter() const
{
    return connListModel()->rowsAsFilter(m_connListView->selectedRows());
}
