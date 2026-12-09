#include "speedlimitswindow.h"

#include <QHeaderView>
#include <QTimer>

#include <conf/confmanager.h>
#include <form/controls/progressitemdelegate.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/speedlimitlistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "speedlimiteditdialog.h"
#include "speedlimitscontroller.h"

using namespace Fort;

namespace {

inline constexpr int SPEED_LIMITS_HEADER_VERSION = 2;

inline constexpr int SPEED_LIMIT_STATUS_INTERVAL_MSEC = 500;

}

SpeedLimitsWindow::SpeedLimitsWindow(QWidget *parent) :
    ListWindow(new SpeedLimitsController(), speedLimitListModel(), parent)
{
    setupTableSpeedLimits();
    setupTableSpeedLimitsHeader();

    // Queues' status of the driver
    setupStatusTimer();

    initialize();

    setupFormWindow(iniUser());
}

QString SpeedLimitsWindow::iniGroup() const
{
    return IniUser::speedLimitWindowGroup();
}

SpeedLimitsController *SpeedLimitsWindow::ctrl() const
{
    return static_cast<SpeedLimitsController *>(ListWindow::ctrl());
}

void SpeedLimitsWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setSpeedLimitsHeader(header->saveState());
    iniUser.setSpeedLimitsHeaderVersion(SPEED_LIMITS_HEADER_VERSION);

    confManager()->saveIniUser();
}

void SpeedLimitsWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(700, 600));

    if (iniUser.speedLimitsHeaderVersion() == SPEED_LIMITS_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.speedLimitsHeader());
    }
}

int SpeedLimitsWindow::listMaxCount() const
{
    return ConfUtil::speedLimitMaxCount();
}

QString SpeedLimitsWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected speed limit?");
}

void SpeedLimitsWindow::addNewItem()
{
    openSpeedLimitEditForm({});
}

void SpeedLimitsWindow::editItem(int row)
{
    const auto &speedLimitRow = speedLimitListModel()->speedLimitRowAt(row);

    openSpeedLimitEditForm(speedLimitRow);
}

void SpeedLimitsWindow::deleteItem(int row)
{
    const auto &speedLimitRow = speedLimitListModel()->speedLimitRowAt(row);
    if (speedLimitRow.isNull())
        return;

    ctrl()->deleteSpeedLimit(speedLimitRow.limitId);
}

void SpeedLimitsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Speed Limits"));
}

void SpeedLimitsWindow::setupTableSpeedLimits()
{
    listView()->setItemDelegateForColumn(
            int(SpeedLimitListColumn::Queue), new ProgressItemDelegate(listView()));
}

void SpeedLimitsWindow::setupTableSpeedLimitsHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(SpeedLimitListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(SpeedLimitListColumn::Queue), QHeaderView::Interactive);
    header->setSectionResizeMode(int(SpeedLimitListColumn::Dropped), QHeaderView::Interactive);
    header->setSectionResizeMode(int(SpeedLimitListColumn::Direction), QHeaderView::Fixed);
    header->setSectionResizeMode(int(SpeedLimitListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(SpeedLimitListColumn::Name), 300);
    header->resizeSection(int(SpeedLimitListColumn::Queue), 140);
    header->resizeSection(int(SpeedLimitListColumn::Dropped), 70);
    header->resizeSection(int(SpeedLimitListColumn::Direction), 30);
    header->resizeSection(int(SpeedLimitListColumn::ModTime), 130);
}

void SpeedLimitsWindow::setupStatusTimer()
{
    m_statusTimer = new QTimer(this);
    m_statusTimer->setInterval(SPEED_LIMIT_STATUS_INTERVAL_MSEC);

    connect(m_statusTimer, &QTimer::timeout, ctrl(), &SpeedLimitsController::readSpeedLimitStatus);

    connect(this, &SpeedLimitsWindow::visibilityChanged, this,
            &SpeedLimitsWindow::updateStatusTimer);
}

void SpeedLimitsWindow::updateStatusTimer()
{
    // The minimized window keeps visible
    const bool isActive = isVisible() && !isMinimized();

    if (isActive == m_statusTimer->isActive())
        return;

    if (isActive) {
        ctrl()->readSpeedLimitStatus();
        m_statusTimer->start();
    } else {
        m_statusTimer->stop();
        ctrl()->clearSpeedLimitStatus();
    }
}

void SpeedLimitsWindow::openSpeedLimitEditForm(const SpeedLimitRow &speedLimitRow)
{
    if (!m_formSpeedLimitEdit) {
        m_formSpeedLimitEdit = new SpeedLimitEditDialog(ctrl(), this);
    }

    m_formSpeedLimitEdit->initialize(speedLimitRow);

    WidgetWindow::showWidget(m_formSpeedLimitEdit);
}
