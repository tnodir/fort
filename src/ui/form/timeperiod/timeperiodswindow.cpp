#include "timeperiodswindow.h"

#include <QHeaderView>

#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/timeperiodlistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "timeperiodeditdialog.h"
#include "timeperiodscontroller.h"

using namespace Fort;

TimePeriodsWindow::TimePeriodsWindow(QWidget *parent) :
    ListWindow(new TimePeriodsController(), timePeriodListModel(), parent)
{
    setupTableTimePeriodsHeader();

    initialize();

    setupFormWindow();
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
    saveListWindowState("timePeriodsHeader");
}

void TimePeriodsWindow::restoreWindowState()
{
    restoreListWindowState("timePeriodsHeader", QSize(700, 500));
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
