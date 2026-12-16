#include "schedulepage.h"

#include <QCheckBox>
#include <QDate>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/firewallconf.h>
#include <form/controls/checkspincombo.h>
#include <form/controls/controlutil.h>
#include <form/controls/labelspin.h>
#include <form/controls/labelspincombo.h>
#include <form/controls/menuutil.h>
#include <form/controls/tableview.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>
#include <task/taskinfo.h>
#include <task/tasklistmodel.h>
#include <task/taskmanager.h>
#include <util/guiutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

const std::array taskIntervalMinuteValues = { 60 * 3, 5, 15, 30, 60 * 1, 60 * 6, 60 * 12, 60 * 24,
    60 * 24 * 7, 60 * 24 * 30 };
const std::array taskRetrySecondsValues = { 3, 0, 20, 60, 2 * 60, 5 * 60, 10 * 60 };

}

SchedulePage::SchedulePage(OptionsController *ctrl, QWidget *parent) :
    OptBasePage(ctrl, parent), m_taskListModel(new TaskListModel(taskManager(), this))
{
    setupUi();
}

void SchedulePage::onResetToDefault()
{
    auto model = taskListModel();

    const int n = model->rowCount();
    for (int i = 0; i < n; ++i) {
        auto &task = model->taskRowAt(i);

        task.resetToDefault();
        model->setTaskRowEdited(i);
    }
}

void SchedulePage::onAboutToSave()
{
    if (conf().taskEdited()) {
        ini().setTaskInfoList(taskListModel()->toVariant());
    }
}

void SchedulePage::onEditResetted()
{
    taskListModel()->setupTaskRows();
}

void SchedulePage::onRetranslateUi()
{
    taskListModel()->refresh();

    retranslateTaskInterval();

    m_btOptions->setText(tr("Options"));

    m_cbTaskRunOnStartup->setText(tr("Run On Startup"));
    m_cbTaskDelayStartup->setText(tr("Delay startup by the retry delay"));
    m_cbTaskDelayStartup->setToolTip(
            tr("Run the task on startup after the delay to retry, not at once"));

    m_lsTaskMaxRetries->label()->setText(tr("Maximum retries count:"));
    m_lscTaskRetrySeconds->label()->setText(tr("Retry delay:"));
    retranslateTaskRetrySeconds();

    m_btTaskRun->setText(tr("Run"));
    m_btTaskAbort->setText(tr("Abort"));
}

void SchedulePage::retranslateTaskInterval()
{
    const QStringList list = { tr("Custom"), tr("Each 5 minutes"), tr("Each 15 minutes"),
        tr("Each 30 minutes"), tr("Hourly"), tr("Each 6 hours"), tr("Each 12 hours"), tr("Daily"),
        tr("Weekly"), tr("Monthly") };

    m_cscTaskInterval->setNames(list);
    m_cscTaskInterval->spinBox()->setSuffix(tr(" minute(s)"));
}

void SchedulePage::retranslateTaskRetrySeconds()
{
    const QStringList list = { tr("Custom"), tr("Disabled"), tr("20 seconds"), tr("1 minute"),
        tr("2 minutes"), tr("5 minutes"), tr("10 minutes") };

    m_lscTaskRetrySeconds->setNames(list);
    m_lscTaskRetrySeconds->spinBox()->setSuffix(tr(" second(s)"));
}

void SchedulePage::setupUi()
{
    auto layout = new QVBoxLayout();

    // Task Details
    setupTaskDetails();

    // Tasks Table
    setupTableTasks();
    setupTableTasksHeader();

    // Actions on tasks table's current changed
    setupTableTasksChanged();

    // Select the task
    setCurrentTaskIndex(0);

    layout->addWidget(m_taskDetailsRow);
    layout->addWidget(m_tableTasks, 1);

    this->setLayout(layout);
}

void SchedulePage::setupTableTasks()
{
    m_tableTasks = new TableView();
    m_tableTasks->setObjectName("tableTasks");
    m_tableTasks->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableTasks->setSelectionBehavior(QAbstractItemView::SelectItems);

    m_tableTasks->setModel(taskListModel());

    connect(m_tableTasks, &TableView::doubleClicked, this, [&](const QModelIndex &index) {
        switch (index.column()) {
        case 0: {
            const auto taskInfo = taskListModel()->taskInfoAt(index.row());
            emit taskManager()->taskDoubleClicked(taskInfo->type());
        } break;
        case 1: {
            m_cscTaskInterval->spinBox()->setFocus();
        } break;
        case 2:
        case 3: {
            m_btOptions->showMenu();
        } break;
        }
    });
}

void SchedulePage::setupTableTasksHeader()
{
    auto header = m_tableTasks->horizontalHeader();

    header->setSectionResizeMode(0, QHeaderView::Fixed);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::Fixed);
    header->setSectionResizeMode(3, QHeaderView::Fixed);
    header->setSectionResizeMode(4, QHeaderView::Stretch);
    header->setSectionResizeMode(5, QHeaderView::Stretch);

    const auto refreshTableTasksHeader = [&] {
        auto hh = m_tableTasks->horizontalHeader();
        hh->resizeSection(0, qRound(hh->width() * 0.38f));

        hh->resizeSection(2, 30);
        hh->resizeSection(3, 30);
    };

    refreshTableTasksHeader();

    connect(header, &QHeaderView::geometriesChanged, this, refreshTableTasksHeader);
}

void SchedulePage::setupTaskDetails()
{
    setupTaskInterval();
    setupTaskOptionsButton();

    m_btTaskRun = ControlUtil::createFlatToolButton(
            ":/icons/play.png", [&] { taskManager()->runTask(currentTaskInfo()->type()); });
    m_btTaskRun->setObjectName("btTaskRun");
    m_btTaskAbort = ControlUtil::createFlatToolButton(
            ":/icons/cancel.png", [&] { taskManager()->abortTask(currentTaskInfo()->type()); });
    m_btTaskAbort->setObjectName("btTaskAbort");

    auto layout = ControlUtil::createHLayout();
    layout->addWidget(m_cscTaskInterval, 1);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addWidget(m_btOptions);
    layout->addWidget(ControlUtil::createVSeparator());
    layout->addWidget(m_btTaskRun);
    layout->addWidget(m_btTaskAbort);

    m_taskDetailsRow = ControlUtil::wrapToWidget(layout);
}

void SchedulePage::setupTaskInterval()
{
    m_cscTaskInterval = new CheckSpinCombo();
    m_cscTaskInterval->setObjectName("cscTaskInterval");
    m_cscTaskInterval->checkBox()->setFont(GuiUtil::fontBold());
    m_cscTaskInterval->spinBox()->setRange(1, 60 * 24 * 30 * 12); // ~Year
    m_cscTaskInterval->setValues(taskIntervalMinuteValues);

    connect(m_cscTaskInterval->checkBox(), &QCheckBox::toggled, this, [&](bool checked) {
        auto &task = currentTaskRow();
        if (task.enabled() == checked)
            return;

        task.setEnabled(checked);
        setCurrentTaskRowEdited();
    });

    connect(m_cscTaskInterval->spinBox(), QOverload<int>::of(&QSpinBox::valueChanged), this,
            [&](int value) {
                auto &task = currentTaskRow();
                if (task.intervalMinutes() == value)
                    return;

                task.setIntervalMinutes(value);
                setCurrentTaskRowEdited();
            });
}

void SchedulePage::setupTaskOptionsButton()
{
    setupTaskStartup();
    setupTaskMaxRetries();
    setupTaskRetrySeconds();

    // Menu
    auto layout = ControlUtil::createVLayoutByWidgets({ m_cbTaskRunOnStartup, m_cbTaskDelayStartup,
            ControlUtil::createHSeparator(), m_lsTaskMaxRetries, m_lscTaskRetrySeconds });

    auto menu = MenuUtil::createMenuByLayout(layout, this);

    m_btOptions = ControlUtil::createButton(":/icons/widgets.png");
    m_btOptions->setObjectName("btOptions");
    m_btOptions->setMenu(menu);
}

void SchedulePage::setupTaskStartup()
{
    m_cbTaskRunOnStartup = ControlUtil::createCheckBox(false, [&](bool checked) {
        auto &task = currentTaskRow();
        if (task.runOnStartup() == checked)
            return;

        task.setRunOnStartup(checked);
        setCurrentTaskRowEdited();
    });
    m_cbTaskRunOnStartup->setObjectName("cbTaskRunOnStartup");
    m_cbTaskRunOnStartup->setIcon(IconCache::icon(":/icons/play.png"));

    m_cbTaskDelayStartup = ControlUtil::createCheckBox(false, [&](bool checked) {
        auto &task = currentTaskRow();
        if (task.delayStartup() == checked)
            return;

        task.setDelayStartup(checked);
        setCurrentTaskRowEdited();
    });
    m_cbTaskDelayStartup->setObjectName("cbTaskDelayStartup");
}

void SchedulePage::setupTaskMaxRetries()
{
    m_lsTaskMaxRetries = new LabelSpin();
    m_lsTaskMaxRetries->setObjectName("lsTaskMaxRetries");
    m_lsTaskMaxRetries->spinBox()->setRange(0, 99);

    // Icon
    const QSize iconSize(16, 16);
    auto icon = ControlUtil::createIconLabel(":/icons/arrow_rotate_clockwise.png", iconSize);

    m_lsTaskMaxRetries->boxLayout()->insertWidget(0, icon);

    connect(m_lsTaskMaxRetries->spinBox(), QOverload<int>::of(&QSpinBox::valueChanged), this,
            [&](int value) {
                auto &task = currentTaskRow();
                if (task.maxRetries() == value)
                    return;

                task.setMaxRetries(value);
                setCurrentTaskRowEdited();
            });
}

void SchedulePage::setupTaskRetrySeconds()
{
    m_lscTaskRetrySeconds = new LabelSpinCombo();
    m_lscTaskRetrySeconds->setObjectName("lscTaskRetrySeconds");
    m_lscTaskRetrySeconds->spinBox()->setRange(0, 60000); // ~16.6 hours
    m_lscTaskRetrySeconds->setValues(taskRetrySecondsValues);

    connect(m_lscTaskRetrySeconds->spinBox(), QOverload<int>::of(&QSpinBox::valueChanged), this,
            [&](int value) {
                auto &task = currentTaskRow();
                if (task.retrySeconds() == value)
                    return;

                task.setRetrySeconds(value);
                setCurrentTaskRowEdited();
            });
}

void SchedulePage::setupTableTasksChanged()
{
    const auto refreshTableTasksChanged = [&] {
        const int taskIndex = currentTaskIndex();
        const bool taskSelected = (taskIndex >= 0);

        const auto taskInfo = taskSelected ? taskListModel()->taskInfoAt(taskIndex) : nullptr;
        setCurrentTaskInfo(taskInfo);

        m_taskDetailsRow->setEnabled(taskSelected);

        if (taskSelected) {
            const auto &task = taskListModel()->taskRowAt(taskIndex);

            m_cscTaskInterval->checkBox()->setChecked(task.enabled());
            m_cscTaskInterval->checkBox()->setText(taskInfo->title());
            m_cscTaskInterval->spinBox()->setValue(task.intervalMinutes());

            m_cbTaskRunOnStartup->setChecked(task.runOnStartup());
            m_cbTaskDelayStartup->setChecked(task.delayStartup());

            m_lsTaskMaxRetries->spinBox()->setValue(task.maxRetries());
            m_lscTaskRetrySeconds->spinBox()->setValue(task.retrySeconds());

            const bool running = taskInfo->running();
            m_btTaskRun->setEnabled(!running);
            m_btTaskAbort->setEnabled(running);
        } else {
            m_cscTaskInterval->checkBox()->setText(QString());
        }
    };

    refreshTableTasksChanged();

    connect(m_tableTasks, &TableView::currentIndexChanged, this, refreshTableTasksChanged);
    connect(taskListModel(), &TaskListModel::dataChanged, this, refreshTableTasksChanged);

    connect(taskListModel(), &TaskListModel::dataEdited, ctrl(), &OptionsController::setTaskEdited);
}

int SchedulePage::currentTaskIndex() const
{
    return m_tableTasks->currentRow();
}

void SchedulePage::setCurrentTaskIndex(int index)
{
    m_tableTasks->selectCell(index);
}

TaskEditInfo &SchedulePage::currentTaskRow()
{
    return taskListModel()->taskRowAt(currentTaskIndex());
}

void SchedulePage::setCurrentTaskRowEdited()
{
    taskListModel()->setTaskRowEdited(currentTaskIndex());
}
