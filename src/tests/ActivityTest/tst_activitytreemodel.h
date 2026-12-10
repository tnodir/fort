#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <activity/activitymanager.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <hostinfo/hostinfocache.h>
#include <log/logentryconn.h>
#include <log/logentryprocstart.h>
#include <model/activitytreemodel.h>
#include <model/connlistmodel.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

#include <mocks/countingappinfocache.h>
#include <mocks/mockdrivermanager.h>

class ActivityTreeModelTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    void startProc(quint32 pid, const QString &name, quint32 parentPid = 1);

    // The process of the Program by its connection
    void startAppProc(quint32 pid, const QString &name, qint64 appId);

    void setAppName(const QString &name, const QString &appName);

    qint64 addApp(const QString &name, const QString &appName);

    QStringList programs() const;
    QList<quint32> pids(const QModelIndex &parent = {}) const;

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };

    NiceMock<CountingAppInfoCache> m_appInfoCache;
    HostInfoCache m_hostInfoCache;
    NiceMock<MockDriverManager> m_driverManager;
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    ActivityManager m_activityManager { ":memory:" };

    std::unique_ptr<ActivityTreeModel> m_model;

private:
    static LogEntryProcStart procStart(quint32 pid, const QString &name);
};

void ActivityTreeModelTest::SetUp()
{
    Q_INIT_RESOURCE(activity_migrations);

    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<HostInfoCache>(m_hostInfoCache);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ActivityManager>(m_activityManager);

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));

    m_confManager.setUp();
    m_activityManager.setUp();

    m_model = std::make_unique<ActivityTreeModel>();
    m_model->setGroupByApps(false);
    m_model->setAllProcs(true);
    m_model->setActive(true);
}

LogEntryProcStart ActivityTreeModelTest::procStart(quint32 pid, const QString &name)
{
    return LogEntryProcStart(pid, "C:\\test\\" + name);
}

void ActivityTreeModelTest::startProc(quint32 pid, const QString &name, quint32 parentPid)
{
    LogEntryProcStart entry = procStart(pid, name);
    entry.setParentPid(parentPid);
    entry.setCreateTime(pid);

    m_activityManager.logProcStart(entry);
    m_activityManager.commitChanges();
}

void ActivityTreeModelTest::startAppProc(quint32 pid, const QString &name, qint64 appId)
{
    LogEntryConn entry;
    entry.setPid(pid);
    entry.setKernelPath(procStart(pid, name).path());
    entry.setAppId(quint32(appId));
    entry.setFlowId(pid);
    entry.setRemoteHost("example.com");

    m_activityManager.logConn(entry);
    startProc(pid, name);
}

void ActivityTreeModelTest::setAppName(const QString &name, const QString &appName)
{
    m_appInfoCache.names[procStart(0, name).path()] = appName;
}

qint64 ActivityTreeModelTest::addApp(const QString &name, const QString &appName)
{
    App app;
    app.appOriginPath = app.appPath = procStart(0, name).path().toLower();
    app.appName = appName;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

QStringList ActivityTreeModelTest::programs() const
{
    QStringList list;

    for (int row = 0; row < m_model->rowCount(); ++row) {
        list.append(m_model->index(row, int(ActivityColumn::Program)).data().toString());
    }

    return list;
}

QList<quint32> ActivityTreeModelTest::pids(const QModelIndex &parent) const
{
    QList<quint32> list;

    for (int row = 0; row < m_model->rowCount(parent); ++row) {
        list.append(m_model->index(row, int(ActivityColumn::ProcessId), parent).data().toUInt());
    }

    return list;
}

TEST_F(ActivityTreeModelTest, sortByProgramCachesNames)
{
    setAppName("a.exe", "Zip");
    setAppName("b.exe", "browser");

    for (quint32 pid = 10; pid < 30; pid += 2) {
        startProc(pid, "a.exe");
        startProc(pid + 1, "b.exe");
    }

    m_appInfoCache.callCount = 0;
    m_model->sort(int(ActivityColumn::Program));
    ASSERT_EQ(m_appInfoCache.callCount, 2);

    ASSERT_EQ(pids(),
            QList<quint32>({ 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 10, 12, 14, 16, 18, 20, 22, 24,
                    26, 28 }));
}

TEST_F(ActivityTreeModelTest, changedNameSortsAgain)
{
    setAppName("a.exe", "Zip");
    setAppName("b.exe", "browser");
    setAppName("c.exe", "Mail");

    startProc(10, "a.exe");
    startProc(11, "b.exe");
    startProc(12, "c.exe");

    m_model->sort(int(ActivityColumn::Program));
    ASSERT_EQ(pids(), QList<quint32>({ 11, 12, 10 }));

    const QPersistentModelIndex index = m_model->index(2, int(ActivityColumn::ProcessId));

    // The new rows are inserted by the old names till the refresh
    setAppName("a.exe", "Archiver");
    startProc(13, "a.exe");
    startProc(14, "c.exe");
    ASSERT_EQ(pids(), QList<quint32>({ 11, 12, 14, 10, 13 }));

    emit m_appInfoCache.cacheChanged();
    ASSERT_EQ(pids(), QList<quint32>({ 10, 13, 11, 12, 14 }));
    ASSERT_EQ(index.row(), 0);
    ASSERT_EQ(index.data().toUInt(), 10u);

    startProc(15, "a.exe");
    ASSERT_EQ(pids(), QList<quint32>({ 10, 13, 15, 11, 12, 14 }));
}

TEST_F(ActivityTreeModelTest, groupedByAppsSortsAgain)
{
    m_model->setGroupByApps(true);

    setAppName("a.exe", "Zip");
    setAppName("b.exe", "browser");
    setAppName("c.exe", "Tool");
    setAppName("d.exe", "archiver");

    // The Program's own name isn't of the cache
    const qint64 appId = addApp("a.exe", "Mail");
    ASSERT_NE(appId, 0);

    startAppProc(10, "a.exe", appId);
    startAppProc(11, "b.exe", appId);
    startProc(12, "c.exe");
    startProc(13, "d.exe");
    startProc(14, "c.exe");

    m_model->sort(int(ActivityColumn::Program));
    ASSERT_EQ(programs(), QStringList({ "archiver", "Mail", "Tool" }));
    ASSERT_EQ(pids(m_model->index(0, 0)), QList<quint32>({ 13 }));
    ASSERT_EQ(pids(m_model->index(1, 0)), QList<quint32>({ 11, 10 }));
    ASSERT_EQ(pids(m_model->index(2, 0)), QList<quint32>({ 12, 14 }));

    const QPersistentModelIndex toolIndex = m_model->index(2, 0);
    const QPersistentModelIndex procIndex =
            m_model->index(1, int(ActivityColumn::ProcessId), m_model->index(1, 0));
    ASSERT_EQ(procIndex.data().toUInt(), 10u);

    setAppName("a.exe", "Agent");
    setAppName("c.exe", "Assistant");
    setAppName("d.exe", "Viewer");
    emit m_appInfoCache.cacheChanged();

    ASSERT_EQ(programs(), QStringList({ "Assistant", "Mail", "Viewer" }));
    ASSERT_EQ(pids(m_model->index(0, 0)), QList<quint32>({ 12, 14 }));
    ASSERT_EQ(pids(m_model->index(1, 0)), QList<quint32>({ 10, 11 }));
    ASSERT_EQ(toolIndex.row(), 0);
    ASSERT_EQ(procIndex.row(), 0);
    ASSERT_EQ(procIndex.data().toUInt(), 10u);

    // The new rows are inserted by the new names
    setAppName("e.exe", "Backup");
    startProc(15, "e.exe");
    startAppProc(16, "a.exe", appId);
    ASSERT_EQ(programs(), QStringList({ "Assistant", "Backup", "Mail", "Viewer" }));
    ASSERT_EQ(pids(m_model->index(2, 0)), QList<quint32>({ 10, 16, 11 }));
}

TEST_F(ActivityTreeModelTest, sortByParent)
{
    setAppName("a.exe", "Zip");
    setAppName("b.exe", "browser");

    startProc(10, "a.exe", /*parentPid=*/0);
    startProc(11, "b.exe", /*parentPid=*/0);
    startProc(12, "c.exe", /*parentPid=*/10);
    startProc(13, "c.exe", /*parentPid=*/11);

    m_model->sort(int(ActivityColumn::Parent));
    ASSERT_EQ(pids(), QList<quint32>({ 10, 11, 13, 12 }));

    setAppName("a.exe", "Archiver");
    emit m_appInfoCache.cacheChanged();
    ASSERT_EQ(pids(), QList<quint32>({ 10, 11, 12, 13 }));
}

TEST_F(ActivityTreeModelTest, changedNameKeepsOtherOrder)
{
    setAppName("a.exe", "Zip");

    startProc(10, "a.exe");
    startProc(11, "b.exe");

    m_model->sort(int(ActivityColumn::Program));
    m_model->sort(int(ActivityColumn::ProcessId), Qt::DescendingOrder);

    int layoutCount = 0;
    QObject::connect(m_model.get(), &ActivityTreeModel::layoutChanged, [&] { ++layoutCount; });

    setAppName("a.exe", "Archiver");
    emit m_appInfoCache.cacheChanged();

    ASSERT_EQ(layoutCount, 0);
    ASSERT_EQ(pids(), QList<quint32>({ 11, 10 }));
}

TEST_F(ActivityTreeModelTest, historyByRows)
{
    m_model->setGroupByApps(true);

    startAppProc(10, "a.exe", /*appId=*/0);

    const auto addBytes = [&](quint32 bytes) {
        logFlowTraf(m_activityManager, { { .flow_id = 10, .traf = { .in_bytes = bytes } } });
        m_activityManager.commitChanges();
    };

    const auto historyBits = [&](const QModelIndex &index) {
        quint64 bits = 0;
        for (const GraphPoint &point : m_model->historyPoints(index, DateUtil::getUnixTime())) {
            bits += point.inBits;
        }
        return bits;
    };

    addBytes(1000);
    ASSERT_EQ(historyBits({}), 0);

    m_model->setHistoryEnabled(true);
    addBytes(100);

    const QModelIndex appIndex = m_model->index(0, 0);
    const QModelIndex procIndex = m_model->index(0, 0, appIndex);
    const QModelIndex flowIndex = m_model->index(0, 0, procIndex);
    ASSERT_TRUE(ActivityTreeModel::isFlowIndex(flowIndex));

    for (const QModelIndex &index : { QModelIndex(), appIndex, procIndex, flowIndex }) {
        ASSERT_EQ(historyBits(index), 800);
    }

    // The inactive model's history begins anew
    m_model->setActive(false);
    addBytes(1000);
    m_model->setActive(true);
    ASSERT_EQ(historyBits({}), 0);

    addBytes(10);
    ASSERT_EQ(historyBits({}), 80);

    m_model->setHistoryEnabled(false);
    ASSERT_EQ(historyBits({}), 0);
}

TEST_F(ActivityTreeModelTest, speedBackgroundByLevels)
{
    constexpr quint32 kb = 1024;

    startAppProc(10, "a.exe", /*appId=*/0);

    const QModelIndex procIndex = m_model->index(0, 0);
    const QModelIndex flowIndex = m_model->index(0, 0, procIndex);
    ASSERT_TRUE(ActivityTreeModel::isFlowIndex(flowIndex));

    const auto background = [](const QModelIndex &index, ActivityColumn column) {
        return index.siblingAtColumn(int(column)).data(Qt::BackgroundRole);
    };

    // The backgrounds by the speeds in bytes per second
    const auto setSpeeds = [&](quint32 inSpeed, quint32 outSpeed) {
        const auto tickBytes = [](quint32 speed) { return speed / 1000.0 * FORT_LOG_TIMER_PERIOD; };

        logFlowTraf(m_activityManager,
                { { .flow_id = 10,
                        .traf = { .in_bytes = quint32(tickBytes(inSpeed)),
                                .out_bytes = quint32(tickBytes(outSpeed)) } } });
        m_activityManager.commitChanges();
    };

    const auto downloadBackground = [&](quint32 speed) {
        setSpeeds(speed, 0);

        const QVariant color = background(flowIndex, ActivityColumn::DownloadSpeed);
        EXPECT_EQ(background(procIndex, ActivityColumn::DownloadSpeed), color);
        EXPECT_FALSE(background(flowIndex, ActivityColumn::UploadSpeed).isValid());
        EXPECT_FALSE(background(flowIndex, ActivityColumn::DownloadTotal).isValid());

        return color;
    };

    const QVariant low = downloadBackground(100 * kb);
    const QVariant medium = downloadBackground(1024 * kb);
    const QVariant high = downloadBackground(10 * 1024 * kb);

    ASSERT_TRUE(low.isValid());
    ASSERT_NE(low, medium);
    ASSERT_NE(medium, high);
    ASSERT_NE(low, high);

    ASSERT_FALSE(downloadBackground(0).isValid());
    ASSERT_FALSE(downloadBackground(100 * kb - 2).isValid());
    ASSERT_EQ(downloadBackground(1024 * kb - 2), low);
    ASSERT_EQ(downloadBackground(10 * 1024 * kb - 2), medium);

    setSpeeds(0, 1024 * kb);
    ASSERT_FALSE(background(flowIndex, ActivityColumn::DownloadSpeed).isValid());
    ASSERT_EQ(background(flowIndex, ActivityColumn::UploadSpeed), medium);
}

TEST_F(ActivityTreeModelTest, addressPortText)
{
    const auto text = [](quint16 port, quint8 ipProto) {
        return ConnListModel::addressPortText("example.com", port, ipProto);
    };

    ASSERT_EQ(text(443, IpProto_TCP), "example.com:https");
    ASSERT_EQ(text(443, IpProto_UDP), "example.com:https (UDP)");
    ASSERT_EQ(text(50000, IpProto_TCP), "example.com:50000");

    // The MLDv2 report's type isn't the IMAP's port
    ASSERT_EQ(text(143, IpProto_ICMPV6), "example.com:143 (ICMPv6)");
}
