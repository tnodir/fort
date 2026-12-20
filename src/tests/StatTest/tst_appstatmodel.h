#pragma once

#include <conf/confappmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <model/appstatmodel.h>

#include <mocks/mockdrivermanager.h>

#include "tst_stat.h"

// Without the driver's conf of the wildcard Programs
class StatConfAppManager : public ConfAppManager
{
public:
    bool updateDriverConf(bool /*onlyFlags*/ = false) override { return true; }
};

class AppStatModelTest : public StatTest
{
    // Test interface
protected:
    void SetUp() override;

    qint64 addProgram(const QString &path, const QString &name, bool isWildcard);
    void addStatApp(const QString &path, qint64 confAppId, qint64 inBytes);

    // The rows' names and downloads, without the "All" one
    QStringList modelRows() const;

protected:
    QTemporaryDir m_dir;

    IniFileSettings m_settings { m_dir.filePath("test.ini") };
    StatConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    NiceMock<MockDriverManager> m_driverManager;
    StatManager m_statManager { ":memory:" };

    AppStatModel m_model;

    qint64 m_wildcardId = 0;
    qint64 m_programId = 0;
};

void AppStatModelTest::SetUp()
{
    StatTest::SetUp();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<StatManager>(m_statManager);

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));

    m_confManager.setUp();
    m_statManager.setUp();

    m_wildcardId = addProgram("C:\\web\\*\\view.exe", "Web's View", /*isWildcard=*/true);
    m_programId = addProgram("C:\\test\\app.exe", "Program", /*isWildcard=*/false);

    addStatApp("C:\\web\\1\\view.exe", m_wildcardId, 100);
    addStatApp("C:\\test\\app.exe", m_programId, 110);
    addStatApp("C:\\test\\old.exe", m_programId, 5);
    addStatApp("C:\\web\\2\\view.exe", m_wildcardId, 20);
    addStatApp("C:\\test\\other.exe", /*confAppId=*/0, 7);

    m_model.setType(TrafUnitType::TrafTotal);
    m_model.initialize();
}

qint64 AppStatModelTest::addProgram(const QString &path, const QString &name, bool isWildcard)
{
    App app;
    app.isWildcard = isWildcard;
    app.appOriginPath = app.appPath = path;
    app.appName = name;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

void AppStatModelTest::addStatApp(const QString &path, qint64 confAppId, qint64 inBytes)
{
    LogEntryProcNew entry(/*pid=*/10, path);
    entry.setAppId(quint32(confAppId));
    ASSERT_TRUE(m_statManager.logProcNew(entry));

    ASSERT_TRUE(m_statManager.sqliteDb()->executeStr(
            QString("INSERT INTO traffic_app VALUES(%1, 1, %2, 0);")
                    .arg(m_statManager.getAppId(path))
                    .arg(inBytes)));
}

QStringList AppStatModelTest::modelRows() const
{
    QStringList list;

    for (int row = 1; row < m_model.rowCount(); ++row) {
        const AppStatRow &appStatRow = m_model.appStatRowAt(row);

        list << appStatRow.appName + ':' + QString::number(appStatRow.bytes.inBytes);
    }

    return list;
}

TEST_F(AppStatModelTest, groupByApps)
{
    ASSERT_NE(m_wildcardId, 0);
    ASSERT_NE(m_programId, 0);

    ASSERT_EQ(modelRows(),
            QStringList({ "t\\app.exe:110", "\\view.exe:100", "\\view.exe:20", "other.exe:7",
                    "t\\old.exe:5" }));
    ASSERT_EQ(m_model.statAppAt(2).confAppId, 0);

    m_model.setGroupByApps(true);
    m_model.reset();

    // Only the wildcard Program's paths are grouped
    ASSERT_EQ(modelRows(),
            QStringList({ "Web's View:120", "t\\app.exe:110", "other.exe:7", "t\\old.exe:5" }));

    // The latest version's path by the first one's id
    ASSERT_EQ(m_model.appStatRowAt(1).appPath, "C:\\web\\2\\view.exe");
    ASSERT_EQ(m_model.statAppAt(1),
            StatApp({ .appId = m_statManager.getAppId("C:\\web\\1\\view.exe"),
                    .confAppId = m_wildcardId }));
    ASSERT_EQ(m_model.statAppAt(2).confAppId, 0);
    ASSERT_TRUE(m_model.statAppAt(0).isNull());
    ASSERT_EQ(m_model.appStatRowAt(0).bytes.inBytes, 242);

    // Sort by the shown names
    m_model.sort(int(AppStatColumn::Program));
    ASSERT_EQ(modelRows().last(), "Web's View:120");
}

TEST_F(AppStatModelTest, groupAppIds)
{
    const auto appId = [&](const QString &path) { return m_statManager.getAppId(path); };

    addStatApp("C:\\web\\3\\view.exe", m_wildcardId, 1);

    const qint64 firstId = appId("C:\\web\\1\\view.exe");
    const qint64 middleId = appId("C:\\web\\2\\view.exe");
    const qint64 lastId = appId("C:\\web\\3\\view.exe");

    // No groups
    ASSERT_EQ(m_model.groupAppId(middleId), middleId);
    ASSERT_EQ(m_model.lastAppId(firstId), firstId);

    m_model.setGroupByApps(true);

    for (const qint64 id : { firstId, middleId, lastId }) {
        ASSERT_EQ(m_model.groupAppId(id), firstId);
        ASSERT_EQ(m_model.lastAppId(id), lastId);
    }

    // The rows out of the groups: "All", of a Program without a wildcard, without a Program
    for (const qint64 id :
            { qint64(0), appId("C:\\test\\old.exe"), appId("C:\\test\\other.exe") }) {
        ASSERT_EQ(m_model.groupAppId(id), id);
        ASSERT_EQ(m_model.lastAppId(id), id);
    }
}

TEST_F(AppStatModelTest, filterGroups)
{
    m_model.setGroupByApps(true);

    const auto filteredRows = [&](const QString &filter) {
        m_model.setTextFilter(filter);
        m_model.reset();
        return modelRows();
    };

    const QStringList wildcardRows = { "Web's View:120" };

    // One version is found, the group is whole
    ASSERT_EQ(filteredRows("/web.1"), wildcardRows);
    ASSERT_EQ(filteredRows("/web.2"), wildcardRows);
    ASSERT_EQ(filteredRows("view.exe"), wildcardRows);

    // By the Program's name
    ASSERT_EQ(filteredRows("web's v"), wildcardRows);
    ASSERT_EQ(filteredRows("/^web's"), wildcardRows);

    // By the name's words in any order
    ASSERT_EQ(filteredRows("view web"), wildcardRows);
    ASSERT_EQ(filteredRows("view web's"), wildcardRows);
    ASSERT_EQ(filteredRows("view absent"), QStringList());

    ASSERT_EQ(filteredRows("other"), QStringList("other.exe:7"));
    ASSERT_EQ(filteredRows("absent"), QStringList());
}

TEST_F(AppStatModelTest, programEdited)
{
    QSignalSpy resetSpy(&m_model, &AppStatModel::modelReset);
    QSignalSpy appUpdatedSpy(&m_confAppManager, &ConfAppManager::appUpdated);

    m_model.setGroupByApps(true);
    ASSERT_TRUE(resetSpy.wait());
    resetSpy.clear();

    // Only the wildcard Programs are shown
    ASSERT_TRUE(m_confAppManager.updateAppName(m_programId, "Program 2"));
    ASSERT_TRUE(appUpdatedSpy.wait());
    ASSERT_FALSE(resetSpy.wait(/*timeout=*/500));

    ASSERT_TRUE(m_confAppManager.updateAppName(m_wildcardId, "Web 2"));
    ASSERT_TRUE(resetSpy.wait());
    ASSERT_EQ(modelRows().first(), "Web 2:120");
}

TEST_F(AppStatModelTest, programDeleted)
{
    QSignalSpy resetSpy(&m_model, &AppStatModel::modelReset);

    m_model.setGroupByApps(true);
    ASSERT_TRUE(resetSpy.wait());
    ASSERT_EQ(modelRows().size(), 4);

    ASSERT_TRUE(m_confAppManager.deleteApps({ m_wildcardId }));

    ASSERT_TRUE(resetSpy.wait());
    ASSERT_EQ(modelRows().size(), 5);
}
