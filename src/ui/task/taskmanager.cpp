#include "taskmanager.h"

#include <conf/confmanager.h>
#include <conf/firewallconf.h>
#include <fortglobal.h>
#include <model/zonelistmodel.h>
#include <util/dateutil.h>

#include "taskinfoapppurger.h"
#include "taskinfocountrydownloader.h"
#include "taskinfoupdatechecker.h"
#include "taskinfozonedownloader.h"

using namespace Fort;

namespace {

inline constexpr int TIMER_STARTUP_SECONDS = 1;
inline constexpr int TIMER_DEFAULT_SECONDS = 5;
inline constexpr int TIMER_MAX_SECONDS = 24 * 60 * 60; // 1 day

}

TaskManager::TaskManager(QObject *parent) : QObject(parent)
{
    setupTasks();

    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &TaskManager::runExpiredTasks);
}

TaskInfoUpdateChecker *TaskManager::taskInfoUpdateChecker() const
{
    return static_cast<TaskInfoUpdateChecker *>(taskInfoAt(TaskInfo::UpdateChecker));
}

TaskInfoZoneDownloader *TaskManager::taskInfoZoneDownloader() const
{
    return static_cast<TaskInfoZoneDownloader *>(taskInfoAt(TaskInfo::ZoneDownloader));
}

TaskInfoAppPurger *TaskManager::taskInfoAppPurger() const
{
    return static_cast<TaskInfoAppPurger *>(taskInfoAt(TaskInfo::AppPurger));
}

TaskInfoCountryDownloader *TaskManager::taskInfoCountryDownloader() const
{
    return static_cast<TaskInfoCountryDownloader *>(taskInfoAt(TaskInfo::CountryDownloader));
}

TaskInfo *TaskManager::taskInfoAt(int row) const
{
    return taskInfoList().at(row);
}

void TaskManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    // The Zones' types and sources tell the Hosts Zones
    Fort::dependency<ZoneListModel>();

    loadSettings();
    initializeTasks();

    setupTimer(TIMER_STARTUP_SECONDS);

    connect(confManager, &ConfManager::confChanged, this, [&](bool onlyFlags, uint editedFlags) {
        if (onlyFlags && (editedFlags & FirewallConf::TaskEdited) == 0)
            return;

        loadSettings();

        runExpiredTasks();
    });

    setupConfImport(confManager);
}

void TaskManager::setupConfImport(ConfManager *confManager)
{
    // The Zones' download walks the Zones of the DB being replaced
    connect(confManager, &ConfManager::aboutToImport, this,
            [&] { abortTask(TaskInfo::ZoneDownloader); });

    // Load the imported Zones from the cache or download them, and write them to the driver.
    // Queued: after the Import is complete, with the imported tasks' settings.
    connect(
            confManager, &ConfManager::imported, this,
            [&] {
                qint64 secsToRun;
                runExpiredTask(taskInfoZoneDownloader(), secsToRun, /*now=*/ {}, /*force=*/true);
            },
            Qt::QueuedConnection);
}

void TaskManager::initializeTasks()
{
    for (TaskInfo *taskInfo : taskInfoList()) {
        taskInfo->initialize();
    }
}

void TaskManager::setupTimer(int secs)
{
    m_timer.stop();

    if (secs >= 0) {
        m_timer.start(secs * 1000);
    }
}

void TaskManager::setupTasks()
{
    appendTaskInfo(new TaskInfoUpdateChecker(*this));
    appendTaskInfo(new TaskInfoZoneDownloader(*this));
    appendTaskInfo(new TaskInfoAppPurger(*this));
    appendTaskInfo(new TaskInfoCountryDownloader(*this));
}

void TaskManager::appendTaskInfo(TaskInfo *taskInfo)
{
    connect(taskInfo, &TaskInfo::workStarted, this, &TaskManager::handleTaskStarted);
    connect(taskInfo, &TaskInfo::workFinished, this, &TaskManager::handleTaskFinished);

    m_taskInfoList.append(taskInfo);
}

void TaskManager::loadSettings()
{
    confManager()->loadTasks(taskInfoList());
}

bool TaskManager::saveSettings()
{
    return confManager()->saveTasks(taskInfoList());
}

bool TaskManager::saveVariant(const QVariant &v)
{
    const QVariantList list = v.toList();

    const int taskCount = taskInfoList().size();
    for (int i = 0; i < taskCount; ++i) {
        TaskInfo *task = taskInfoAt(i);
        task->editFromVariant(list.value(i));
    }

    return saveSettings();
}

void TaskManager::runTask(qint8 taskType)
{
    auto taskInfo = taskInfoByType(taskType);
    if (Q_LIKELY(taskInfo)) {
        taskInfo->run();
    }
}

void TaskManager::abortTask(qint8 taskType)
{
    auto taskInfo = taskInfoByType(taskType);
    if (Q_LIKELY(taskInfo)) {
        taskInfo->abortTask();
    }
}

void TaskManager::runZonesTask(quint32 zonesMask)
{
    taskInfoZoneDownloader()->runZones(zonesMask);
}

void TaskManager::handleTaskStarted()
{
    auto taskInfo = qobject_cast<TaskInfo *>(sender());

    emit taskStarted(taskInfo->type());
}

void TaskManager::handleTaskFinished(bool success)
{
    auto taskInfo = qobject_cast<TaskInfo *>(sender());

    taskInfo->processResult(success);

    saveSettings();

    // Plan the next run or the retry: the timer may sleep till the time planned before a manual run
    setupTimer(TIMER_DEFAULT_SECONDS);

    emit taskFinished(taskInfo->type());
}

void TaskManager::runExpiredTasks()
{
    const QDateTime now = DateUtil::now();
    qint64 sleepSecs = -1;

    for (TaskInfo *taskInfo : taskInfoList()) {
        qint64 secsToRun;
        if (runExpiredTask(taskInfo, secsToRun, now)) {
            sleepSecs = (sleepSecs < 0) ? secsToRun : qMin(sleepSecs, secsToRun);
        }
    }

    m_isFirstRun = false;

    const int secs = qMin(sleepSecs, TIMER_MAX_SECONDS);

    setupTimer(secs);
}

bool TaskManager::runExpiredTask(
        TaskInfo *taskInfo, qint64 &secsToRun, const QDateTime &now, bool force)
{
    if (!taskInfo->enabled())
        return false;

    // The Zones' forced run follows the current one, which may be a retry of some Zones
    if (taskInfo->running() && !force) {
        secsToRun = TIMER_DEFAULT_SECONDS;
        return true;
    }

    secsToRun = force ? 0 : taskInfo->secondsToRun(now, m_isFirstRun);

    if (secsToRun <= 1) {
        secsToRun = TIMER_DEFAULT_SECONDS;

        if (taskInfo->hasFailedRun() && !force) {
            taskInfo->runRetry();
        } else {
            taskInfo->run();
        }
    }

    return true;
}

TaskInfo *TaskManager::taskInfoByType(qint8 taskType) const
{
    switch (taskType) {
    case TaskInfo::UpdateChecker:
        return taskInfoUpdateChecker();
    case TaskInfo::ZoneDownloader:
        return taskInfoZoneDownloader();
    case TaskInfo::AppPurger:
        return taskInfoAppPurger();
    case TaskInfo::CountryDownloader:
        return taskInfoCountryDownloader();
    default:
        Q_UNREACHABLE();
        return nullptr;
    }
}
