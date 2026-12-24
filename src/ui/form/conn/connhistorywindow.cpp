#include "connhistorywindow.h"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStackedWidget>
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
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>

#include "connhistorycontroller.h"
#include "connhistoryfilterarea.h"

using namespace Fort;

namespace {

inline constexpr int connsHeaderVersion = 1;

const char *const connsHeaderName = "connsHeader";

// The recorded name, else the address
QString rowHostName(const ConnRow &row)
{
    return !row.remoteHost.isEmpty() ? row.remoteHost
                                     : NetFormatUtil::ipToText(row.remoteIp, row.isIPv6);
}

}

ConnHistoryWindow::ConnHistoryWindow(QWidget *parent) :
    ConnBaseWindow(parent),
    m_ctrl(new ConnHistoryController(this)),
    m_connsModel(new ConnHistoryModel(this))
{
    setupUi();

    connsModel()->initialize();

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

    confManager()->saveIniUser();
}

void ConnHistoryWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(1100, 600));

    restoreIniWindowHeader(m_connsView->horizontalHeader(), connsHeaderName, connsHeaderVersion);
}

void ConnHistoryWindow::showEvent(QShowEvent *event)
{
    FormWindow::showEvent(event);

    connsModel()->setActive(true);
}

void ConnHistoryWindow::hideEvent(QHideEvent *event)
{
    FormWindow::hideEvent(event);

    connsModel()->setActive(false);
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
    m_actRemoveApp->setText(tr("Remove Program's History"));

    m_filterArea->retranslateUi();

    m_btRefresh->setText(tr("Refresh"));

    retranslateTrafUnits();

    updateHistEnabled();
    updateTotals();

    connsModel()->refreshTexts();

    appInfoRow()->retranslateUi();

    this->setWindowTitle(tr("Connections History"));
}

void ConnHistoryWindow::retranslateTrafUnits()
{
    m_labelTrafUnits->setText(tr("Units:"));

    ControlUtil::setComboBoxTexts(m_comboTrafUnit, TrafficWindow::trafUnitNames());
    m_comboTrafUnit->setCurrentIndex(iniUser().connHistoryTrafUnit());
}

void ConnHistoryWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Connections
    setupConnsView();
    setupConnsHeader();

    // Hint instead of the tables
    setupHintLabel();

    m_stack = new QStackedWidget();
    m_stack->addWidget(m_connsView);
    m_stack->addWidget(m_labelHint);

    // Totals
    setupTotals();

    setupHeaderConnections();

    // App Info Row
    setupAppInfoRow({ m_connsView });

    // Actions on the current row's change
    setupCurrentRowChanged();

    setupModel(connsModel(), m_connsView);

    updateTrafUnit();

    // Layout
    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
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
            ":/icons/arrow_refresh_small.png", [&] { connsModel()->reload(); });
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
}

void ConnHistoryWindow::setupHeaderConnections()
{
    setupEditConnections();
    setupConnRowAction(m_actFilterHost,
            [&](const ConnRow &row) { m_filterArea->setHostName(rowHostName(row)); });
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
    updateRowActions();

    connect(m_connsView, &TableView::currentIndexChanged, this,
            &ConnHistoryWindow::updateRowActions);
}

const ConnRow &ConnHistoryWindow::currentConnRow() const
{
    return connsModel()->connRowAt(m_connsView->currentRow());
}

QString ConnHistoryWindow::selectedRowsAsFilter() const
{
    return connsModel()->rowsAsFilter(m_connsView->selectedRows());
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

                // Not by the history's change only: a long period isn't reloaded by it
                connsModel()->reload();
            },
            confirmText);
}

void ConnHistoryWindow::updateFilter()
{
    ConnHistoryFilter filter = m_filterArea->filter();
    filter.text = editSearch()->text();

    connsModel()->setFilter(filter);
}

void ConnHistoryWindow::updateTrafUnit()
{
    const auto trafUnit = TrafUnitType::TrafUnit(iniUser().connHistoryTrafUnit());

    connsModel()->setUnit(trafUnit);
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

    m_stack->setCurrentWidget(isDbOpened ? static_cast<QWidget *>(m_connsView) : m_labelHint);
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
    const auto *model = connsModel();

    const auto numberText = [&](int v) { return locale().toString(v); };

    const int rowCount = model->rowCount();
    const int totalCount = model->totalCount();

    const QString countText = (rowCount == totalCount)
            ? tr("Shown: %1").arg(numberText(rowCount))
            : tr("Shown: %1 of %2").arg(numberText(rowCount), numberText(totalCount));

    TrafUnitType unitType;
    unitType.setUnit(model->unit());

    const auto trafText = [&](ConnHistoryColumn column, qint64 bytes) {
        return ConnHistoryModel::columnName(column) + ": " + unitType.formatTrafUnit(bytes);
    };

    const auto &bytes = model->totalBytes();

    m_labelTotals->setText(
            QStringList({ countText, trafText(ConnHistoryColumn::Download, bytes.inBytes),
                                trafText(ConnHistoryColumn::Upload, bytes.outBytes),
                                trafText(ConnHistoryColumn::Sum, bytes.sum()) })
                    .join("   "));

    m_labelTotals->setToolTip(tr("Traffic of the whole connections, not only of the period")
            + "\n\n"
            + tr("At most %1 first rows are shown by the sort")
                    .arg(numberText(HistoryModel::maxRowCount)));
}

void ConnHistoryWindow::updateRowActions()
{
    const bool rowSelected = (m_connsView->currentRow() >= 0);

    setRowActionsEnabled(rowSelected, /*appSelected=*/rowSelected);

    m_actFilterHost->setEnabled(rowSelected);
    m_actRemoveApp->setEnabled(rowSelected);
}
