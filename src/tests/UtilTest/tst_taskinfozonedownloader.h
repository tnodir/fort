#pragma once

#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <functional>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/confmanager.h>
#include <conf/confzonemanager.h>
#include <conf/zone.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <fortmanager.h>
#include <model/zonelistmodel.h>
#include <task/taskinfozonedownloader.h>
#include <task/taskmanager.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

namespace {

class ZonesTaskManager : public TaskManager
{
public:
    using TaskManager::runExpiredTasks;
    using TaskManager::setupConfImport;
};

}

// The Zones of local files: a missing file fails its Zone
class TaskInfoZoneDownloaderTest : public Test
{
protected:
    void SetUp() override;

    QString filePath(const QString &zoneName) const;

    void addZone(Zone &zone, const QString &zoneName);
    void writeZoneFile(const QString &zoneName);

    // Returns the run's success
    bool runTask(const std::function<void()> &run);
    bool runAll();
    bool runExpired();

    int takeZonesRun();

    Zone loadZone(const Zone &zone) const;

    TaskInfoZoneDownloader *task() const { return m_taskManager.taskInfoZoneDownloader(); }

protected:
    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfZoneManager m_confZoneManager;
    DriverManager m_driverManager { nullptr, /*useDevice=*/false };
    ZoneListModel m_zoneListModel;
    ZonesTaskManager m_taskManager;

    // Each Zone's result is an update
    QSignalSpy m_zoneUpdatedSpy { &m_confZoneManager, &ConfZoneManager::zoneUpdated };

    Zone m_goodZone;
    Zone m_badZone;
};

void TaskInfoZoneDownloaderTest::SetUp()
{
    FortManager::setupResources();

    ASSERT_TRUE(FileUtil::makePath("./zones/"));

    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<ZoneListModel>(m_zoneListModel);
    m_ioc.set<TaskManager>(m_taskManager);

    Fort::dependency<ZoneListModel>();

    task()->setEnabled(true);
    task()->setMaxRetries(5);
    task()->setRetrySeconds(0);

    addZone(m_goodZone, "good");
    addZone(m_badZone, "bad");

    writeZoneFile("good");
}

QString TaskInfoZoneDownloaderTest::filePath(const QString &zoneName) const
{
    return m_tempDir.filePath(zoneName + ".txt");
}

void TaskInfoZoneDownloaderTest::addZone(Zone &zone, const QString &zoneName)
{
    zone.customUrl = true;
    zone.zoneName = zoneName;
    zone.sourceCode = "file";
    zone.url = filePath(zoneName);

    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
}

void TaskInfoZoneDownloaderTest::writeZoneFile(const QString &zoneName)
{
    ASSERT_TRUE(FileUtil::writeFile(filePath(zoneName), "1.1.1.1\n"));
}

bool TaskInfoZoneDownloaderTest::runTask(const std::function<void()> &run)
{
    QSignalSpy spy(task(), &TaskInfo::workFinished);

    run();

    const bool finished = !spy.isEmpty() || spy.wait();
    EXPECT_TRUE(finished);

    return finished && spy.first().first().toBool();
}

bool TaskInfoZoneDownloaderTest::runAll()
{
    return runTask([&] { m_taskManager.runTask(TaskInfo::ZoneDownloader); });
}

bool TaskInfoZoneDownloaderTest::runExpired()
{
    return runTask([&] { m_taskManager.runExpiredTasks(); });
}

int TaskInfoZoneDownloaderTest::takeZonesRun()
{
    const int count = m_zoneUpdatedSpy.count();
    m_zoneUpdatedSpy.clear();
    return count;
}

Zone TaskInfoZoneDownloaderTest::loadZone(const Zone &zone) const
{
    Zone loaded;
    EXPECT_TRUE(m_confZoneManager.loadZoneById(loaded, zone.zoneId));
    return loaded;
}

TEST_F(TaskInfoZoneDownloaderTest, failedZonesAreRetried)
{
    ASSERT_FALSE(runAll());
    ASSERT_EQ(takeZonesRun(), 2);

    const auto goodLastRun = loadZone(m_goodZone).lastRun;
    ASSERT_TRUE(goodLastRun.isValid());

    // The retry is of the failed Zone only
    ASSERT_FALSE(runExpired());
    ASSERT_EQ(takeZonesRun(), 1);
    ASSERT_EQ(loadZone(m_goodZone).lastRun, goodLastRun);
    ASSERT_TRUE(task()->hasFailedRun());

    // A manual run is of all the Zones
    ASSERT_FALSE(runAll());
    ASSERT_EQ(takeZonesRun(), 2);

    // The succeeded retry is the task's success
    ASSERT_TRUE(task()->lastSuccess().isNull());
    writeZoneFile("bad");

    ASSERT_TRUE(runExpired());
    ASSERT_EQ(takeZonesRun(), 1);
    ASSERT_EQ(loadZone(m_badZone).addressCount, 1);

    ASSERT_FALSE(task()->hasFailedRun());
    ASSERT_FALSE(task()->lastSuccess().isNull());
    ASSERT_EQ(task()->lastSuccess(), task()->lastRun());
}

TEST_F(TaskInfoZoneDownloaderTest, retryAfterRunOfFailedZone)
{
    ASSERT_FALSE(runAll());

    writeZoneFile("bad");

    ASSERT_TRUE(runTask([&] { m_taskManager.runZonesTask(Zone::zoneBit(m_badZone.zoneId)); }));
    ASSERT_TRUE(task()->hasFailedRun()); // the run of some Zones isn't the task's one
    takeZonesRun();

    // No Zone is left to retry
    ASSERT_TRUE(runExpired());
    ASSERT_EQ(takeZonesRun(), 0);
    ASSERT_FALSE(task()->hasFailedRun());
    ASSERT_FALSE(task()->lastSuccess().isNull());
}

TEST_F(TaskInfoZoneDownloaderTest, retryWithoutRemovedZone)
{
    ASSERT_FALSE(runAll());

    ASSERT_TRUE(m_confZoneManager.deleteZone(m_badZone.zoneId));
    takeZonesRun();

    ASSERT_TRUE(runExpired());
    ASSERT_EQ(takeZonesRun(), 0);
    ASSERT_FALSE(task()->hasFailedRun());
}

TEST_F(TaskInfoZoneDownloaderTest, failedDisabledZoneIsNotRetried)
{
    ASSERT_TRUE(m_confZoneManager.updateZoneEnabled(m_badZone.zoneId, false));

    ASSERT_TRUE(runAll());
    ASSERT_FALSE(task()->hasFailedRun());
}

TEST_F(TaskInfoZoneDownloaderTest, importRunsAllZonesAfterRetry)
{
    m_taskManager.setupConfImport(&m_confManager);

    ASSERT_FALSE(runAll());
    takeZonesRun();

    // The imported conf's reload may start the retry before the queued run of all the Zones
    ASSERT_FALSE(runTask([&] {
        emit m_confManager.imported();
        m_taskManager.runExpiredTasks();
    }));
    ASSERT_TRUE(task()->running());

    ASSERT_FALSE(runTask([] { }));
    ASSERT_EQ(takeZonesRun(), 1 + 2);
}

TEST_F(TaskInfoZoneDownloaderTest, zoneChangedDuringRunIsReadAgain)
{
    writeZoneFile("bad");

    const QString otherPath = filePath("other");
    ASSERT_TRUE(FileUtil::writeFile(otherPath, "2.2.2.2\n3.3.3.3\n"));

    ASSERT_TRUE(runTask([&] {
        m_taskManager.runTask(TaskInfo::ZoneDownloader);

        m_goodZone.url = otherPath;
        ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(m_goodZone));
    }));

    // The run's addresses are of the previous file
    Zone zone = loadZone(m_goodZone);
    ASSERT_EQ(zone.addressCount, 1);
    ASSERT_TRUE(zone.textChecksum.isEmpty());
    ASSERT_TRUE(zone.sourceModTime.isNull());

    ASSERT_FALSE(loadZone(m_badZone).textChecksum.isEmpty());

    ASSERT_TRUE(runAll());

    zone = loadZone(m_goodZone);
    ASSERT_EQ(zone.addressCount, 2);
    ASSERT_FALSE(zone.textChecksum.isEmpty());
    ASSERT_TRUE(zone.sourceModTime.isValid());
}

TEST_F(TaskInfoZoneDownloaderTest, emptyTextZoneSucceeds)
{
    writeZoneFile("bad");

    Zone zone;
    zone.zoneName = "text";
    zone.sourceCode = "text";
    zone.textInline = "1.1.1.1";
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    ASSERT_TRUE(runAll());
    ASSERT_EQ(loadZone(zone).addressCount, 1);

    zone.textInline = {};
    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    ASSERT_TRUE(runAll());
    ASSERT_FALSE(task()->hasFailedRun());

    const Zone loaded = loadZone(zone);
    ASSERT_EQ(loaded.addressCount, 0);
    ASSERT_EQ(loaded.lastSuccess, loaded.lastRun);
}
