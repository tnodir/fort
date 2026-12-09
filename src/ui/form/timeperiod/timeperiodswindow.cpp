#include "timeperiodswindow.h"

#include <QHeaderView>

#include <conf/confmanager.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/timeperiodlistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "timeperiodeditdialog.h"
#include "timeperiodscontroller.h"

using namespace Fort;

namespace {

inline constexpr int TIME_PERIODS_HEADER_VERSION = 1;

}

TimePeriodsWindow::TimePeriodsWindow(QWidget *parent) :
    ListWindow(new TimePeriodsController(), timePeriodListModel(), parent)
{
    setupTableTimePeriodsHeader();

    initialize();

    setupFormWindow(iniUser());
}

QString TimePeriodsWindow::iniGroup() const
{
    return IniUser::timePeriodWindowGroup();
}

TimePeriodsController *TimePeriodsWindow::ctrl() const
{
    return static_cast<TimePeriodsController *>(ListWindow::ctrl());
}

void TimePeriodsWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setTimePeriodsHeader(header->saveState());
    iniUser.setTimePeriodsHeaderVersion(TIME_PERIODS_HEADER_VERSION);

    confManager()->saveIniUser();
}

void TimePeriodsWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(700, 500));

    if (iniUser.timePeriodsHeaderVersion() == TIME_PERIODS_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.timePeriodsHeader());
    }
}

int TimePeriodsWindow::listMaxCount() const
{
    return ConfUtil::timePeriodMaxCount();
}

QString TimePeriodsWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected time period?");
}

void TimePeriodsWindow::addNewItem()
{
    openTimePeriodEditForm({});
}

void TimePeriodsWindow::editItem(int row)
{
    const auto &timePeriodRow = timePeriodListModel()->timePeriodRowAt(row);

    openTimePeriodEditForm(timePeriodRow);
}

void TimePeriodsWindow::deleteItem(int row)
{
    const auto &timePeriodRow = timePeriodListModel()->timePeriodRowAt(row);
    if (timePeriodRow.isNull())
        return;

    ctrl()->deleteTimePeriod(timePeriodRow.periodId);
}

void TimePeriodsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Time Periods"));
}

void TimePeriodsWindow::setupTableTimePeriodsHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(TimePeriodListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(TimePeriodListColumn::Intervals), QHeaderView::Interactive);
    header->setSectionResizeMode(int(TimePeriodListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(TimePeriodListColumn::Name), 200);
    header->resizeSection(int(TimePeriodListColumn::Intervals), 300);
    header->resizeSection(int(TimePeriodListColumn::ModTime), 130);
}

void TimePeriodsWindow::openTimePeriodEditForm(const TimePeriodRow &timePeriodRow)
{
    if (!m_formTimePeriodEdit) {
        m_formTimePeriodEdit = new TimePeriodEditDialog(ctrl(), this);
    }

    m_formTimePeriodEdit->initialize(timePeriodRow);

    WidgetWindow::showWidget(m_formTimePeriodEdit);
}
