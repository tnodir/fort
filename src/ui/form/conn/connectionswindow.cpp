#include "connectionswindow.h"

#include <QCheckBox>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <appinfo/appinfocache.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/menuutil.h>
#include <form/controls/searchfield.h>
#include <form/controls/tableview.h>
#include <form/opt/pages/optmainpage.h>
#include <form/prog/programeditdialog.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connsearchmodel.h>
#include <user/iniuser.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/net/actionrange.h>
#include <util/net/netformatutil.h>
#include <util/osutil.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "connectionscontroller.h"
#include "connfilterarea.h"

using namespace Fort;

namespace {

inline constexpr auto iconSize = QSize(16, 16);

// The unchecked button's icon is grayed
void updateLogConnButton(
        QToolButton *c, bool enabled, const QString &onText, const QString &offText)
{
    c->setChecked(enabled);
    c->setToolTip(enabled ? onText : offText);
}

QToolButton *createLogConnButton(quint8 actionTypeId, const std::function<void()> &onClicked)
{
    const auto iconPath = ActionRange::actionTypeIconPath(actionTypeId);

    auto c = ControlUtil::createIconToolButton(QString(), onClicked);
    c->setCheckable(true);
    c->setIcon(IconUtil::grayUncheckedIcon(iconPath, iconSize));

    return c;
}

}

ConnectionsWindow::ConnectionsWindow(QWidget *parent) :
    ConnectionsWindow(new ConnSearchModel(), parent, {})
{
    initialize();

    setupFormWindow(iniUser());
}

ConnectionsWindow::ConnectionsWindow(
        ConnSearchModel *connListModel, QWidget *parent, Qt::WindowFlags f) :
    FormWindow(parent, f), m_ctrl(new ConnectionsController(this)), m_connListModel(connListModel)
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

    m_actAddProgram->setVisible(false);
    m_actFilterApp->setVisible(false);
    m_actRemoveConns->setVisible(false);
    m_actRemoveConnsTill->setVisible(false);
    m_actRemoveAppConns->setVisible(false);

    disconnect(m_connListView, &TableView::doubleClicked, m_actAddProgram, &QAction::trigger);
}

void ConnectionsWindow::hideClearAll()
{
    for (auto w : m_clearAllWidgets) {
        w->hide();
    }

    m_actClearAll->setVisible(false);
}

void ConnectionsWindow::hideFilter()
{
    m_filterArea->hide();

    m_actFilterApp->setVisible(false);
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
    updateLogConnButton(m_btLogAllowedConn, logAllowedConn(),
            tr("Allowed connections are collected"), tr("Allowed connections are not collected"));
    updateLogConnButton(m_btLogBlockedConn, logBlockedConn(),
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

    m_btEdit->setText(tr("Edit"));
    m_actAddFilter->setText(tr("Add Filter"));
    m_actAddProgram->setText(tr("Add Program"));
    m_actFilterApp->setText(tr("Filter by Program"));
    m_actCopyAsFilter->setText(tr("Copy as Filter"));
    m_actCopy->setText(tr("Copy"));
    m_actLookupIp->setText(tr("Lookup IP"));

    m_actFilterSim->setText(tr("Filter Simulator"));
    m_actRemoveConns->setText(tr("Remove"));
    m_actRemoveConnsTill->setText(tr("Remove Till This Row"));
    m_actRemoveAppConns->setText(tr("Remove Program's Connections"));
    m_actClearAll->setText(tr("Clear All"));
    m_actFind->setText(tr("Find"));

    m_btClearAll->setText(tr("Clear All"));

    m_filterArea->retranslateUi();
    updateConnsCount();

    m_cbAutoScroll->setText(tr("Auto scroll"));

    updateLogConnIcons();
    m_iconLogAlertedConn->setToolTip(
            tr("Only the connections of alerted programs or marked by the Alert action are "
               "collected"));

    connListModel()->refreshTexts();

    m_appInfoRow->retranslateUi();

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
    setupAppInfoRow();

    // Actions on conns table's current changed
    setupTableConnsChanged();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_connListView, 1);
    layout->addWidget(m_appInfoRow);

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

    connect(m_btClearAll, &QAbstractButton::clicked, m_actClearAll, &QAction::trigger);

    // Search
    setupEditSearch();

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

    m_editWidgets = { m_btEdit, editSeparator };
    m_clearAllWidgets = { m_btClearAll, clearAllSeparator };

    layout->addWidget(m_btEdit);
    layout->addWidget(editSeparator);
    layout->addWidget(m_btClearAll);
    layout->addWidget(clearAllSeparator);
    layout->addWidget(m_editSearch);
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

void ConnectionsWindow::setupEditMenu()
{
    auto menu = MenuUtil::createMenu(this);

    m_actAddFilter = menu->addAction(IconCache::icon(":/icons/filter_add.png"), QString());
    m_actAddFilter->setObjectName("actAddFilter");
    m_actAddFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_N);

    m_actAddProgram = menu->addAction(IconCache::icon(":/icons/application.png"), QString());
    m_actAddProgram->setObjectName("actAddProgram");
    m_actAddProgram->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actFilterApp = menu->addAction(IconCache::icon(":/icons/table_tab_search.png"), QString());
    m_actFilterApp->setObjectName("actFilterApp");

    menu->addSeparator();

    m_actCopyAsFilter = menu->addAction(IconCache::icon(":/icons/script.png"), QString());
    m_actCopyAsFilter->setObjectName("actCopyAsFilter");
    m_actCopyAsFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_C);

    m_actCopy = menu->addAction(IconCache::icon(":/icons/page_copy.png"), QString());
    m_actCopy->setObjectName("actCopy");
    m_actCopy->setShortcut(Qt::Key_Copy);

    m_actLookupIp = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actLookupIp->setObjectName("actLookupIp");
    m_actLookupIp->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_L);

    m_actFilterSim = menu->addAction(IconCache::icon(":/icons/filter.png"), QString());
    m_actFilterSim->setObjectName("actFilterSim");

    m_actRemoveConns = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveConns->setObjectName("actRemoveConns");
    m_actRemoveConns->setShortcut(Qt::Key_Delete);

    m_actRemoveConnsTill = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveConnsTill->setObjectName("actRemoveConnsTill");

    m_actRemoveAppConns = menu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveAppConns->setObjectName("actRemoveAppConns");

    m_actClearAll = menu->addAction(IconCache::icon(":/icons/broom.png"), QString());
    m_actClearAll->setObjectName("actClearAll");

    menu->addSeparator();

    m_actFind = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actFind->setObjectName("actFind");
    m_actFind->setShortcut(QKeySequence::Find);

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(menu);
}

void ConnectionsWindow::setupHeaderConnections()
{
    setupConnRowAction(m_actAddFilter, [&](const ConnRow &connRow) { addConnFilter(connRow); });
    setupConnRowAction(m_actAddProgram, [&](const ConnRow &connRow) {
        windowManager()->openProgramEditForm(connRow.appPath, connRow.confAppId, this);
    });
    setupConnRowAction(m_actFilterApp, [&](const ConnRow &connRow) { filterConnApp(connRow); });
    connect(m_actCopyAsFilter, &QAction::triggered, this, [&] {
        const auto rows = m_connListView->selectedRows();
        const auto text = connListModel()->rowsAsFilter(rows);

        GuiUtil::setClipboardData(text);
    });
    connect(m_actCopy, &QAction::triggered, m_connListView, &TableView::copySelectedText);
    setupConnRowAction(m_actLookupIp, [&](const ConnRow &connRow) {
        OsUtil::openIpLocationUrl(NetFormatUtil::ipToText(connRow.remoteIp, connRow.isIPv6));
    });

    setupConnRowAction(m_actFilterSim,
            [&](const ConnRow &connRow) { windowManager()->showFilterSimWindowConn(connRow); });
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
    connect(m_actClearAll, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(this, [&] { clearConns(); }, clearConnsConfirmText());
    });
    ControlUtil::setupFindAction(m_actFind, m_editSearch);
}

void ConnectionsWindow::setupConnRowAction(
        QAction *action, const std::function<void(const ConnRow &connRow)> &func)
{
    connect(action, &QAction::triggered, this, [this, func] {
        const auto &connRow = currentConnRow();

        if (!connRow.isNull()) {
            func(connRow);
        }
    });
}

void ConnectionsWindow::filterConnApp(const ConnRow &connRow)
{
    const App app = confAppManager()->appByIdOrPath(connRow.confAppId, connRow.appPath);

    const QString appName =
            app.appName.isEmpty() ? appInfoCache()->appName(connRow.appPath) : app.appName;

    m_filterArea->setApp(app, appName);

    connListModel()->setConnFilter(m_filterArea->filter());
}

void ConnectionsWindow::setupEditSearch()
{
    m_editSearch = ControlUtil::createSearchEdit(
            [&](const QString &text) { connListModel()->setTextFilter(text); });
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
    m_btLogAllowedConn =
            createLogConnButton(FORT_RULE_FILTER_ACTION_ALLOW, [&] { saveLogConnFlags(); });
    m_btLogAllowedConn->setObjectName("btLogAllowedConn");

    m_btLogBlockedConn =
            createLogConnButton(FORT_RULE_FILTER_ACTION_BLOCK, [&] { saveLogConnFlags(); });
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
    m_connListView = new TableView();
    m_connListView->setObjectName("connListView");
    m_connListView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_connListView->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_connListView->setModel(connListModel());
    m_connListView->keepSelectionByIds();

    m_connListView->setMenu(m_btEdit->menu());

    connect(m_connListView, &TableView::doubleClicked, m_actAddProgram, &QAction::trigger);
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

void ConnectionsWindow::setupAppInfoRow()
{
    m_appInfoRow = new AppInfoRow();
    m_appInfoRow->setObjectName("appInfoRow");

    const auto refreshAppInfoVersion = [&] {
        const auto &connRow = currentConnRow();
        const auto appPath = connRow.isNull() ? QString() : connRow.appPath;

        m_appInfoRow->refreshAppInfoVersion(appPath, appInfoCache());
    };

    refreshAppInfoVersion();

    connect(m_connListView, &TableView::currentIndexChanged, this, refreshAppInfoVersion);
    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, refreshAppInfoVersion);
}

void ConnectionsWindow::setupTableConnsChanged()
{
    const auto refreshTableConnsChanged = [&] {
        const int connIndex = connListCurrentIndex();
        const bool connSelected = (connIndex >= 0);

        m_actAddFilter->setEnabled(connSelected);
        m_actAddProgram->setEnabled(connSelected);
        m_actFilterApp->setEnabled(connSelected);
        m_actCopyAsFilter->setEnabled(connSelected);
        m_actCopy->setEnabled(connSelected);
        m_actLookupIp->setEnabled(connSelected);
        m_actFilterSim->setEnabled(connSelected);

        /* Removing till the row would remove the filtered out or other sorted connections too */
        const bool canRemoveTill =
                !(connListModel()->isFiltering() || connListModel()->isSorting());

        m_actRemoveConns->setEnabled(connSelected);
        m_actRemoveConnsTill->setEnabled(connSelected && canRemoveTill);
        m_actRemoveAppConns->setEnabled(connSelected);
        m_appInfoRow->setVisible(connSelected);
    };

    refreshTableConnsChanged();

    connect(m_connListView, &TableView::currentIndexChanged, this, refreshTableConnsChanged);
}

void ConnectionsWindow::addConnFilter(const ConnRow &connRow)
{
    // The model's row cache may change while the form is shown
    const Conn conn = connRow;

    auto form = windowManager()->openProgramEditForm(conn.appPath, connRow.confAppId, this);

    form->addConnFilter(conn);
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
