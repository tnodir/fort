#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <model/applistmodel.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>
#include <util/stringutil.h>

// Without the driver's conf of the wildcard Programs
class AppListConfAppManager : public ConfAppManager
{
public:
    bool updateDriverConf(bool /*onlyFlags*/ = false) override { return true; }
};

class AppListModelTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    void addApps(const QStringList &paths);

    QStringList modelPaths(Qt::CheckState systemState);

    qint64 addGroupsApp(const QString &path, quint32 groups);

    QVector<qint64> filterAppIds(const GroupFilter &filter);

protected:
    IocContainer m_ioc;

    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    AppListConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    NiceMock<MockDriverManager> m_driverManager;

    AppListModel m_model;
};

void AppListModelTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<DriverManager>(m_driverManager);

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));

    m_confManager.setUp();
}

void AppListModelTest::addApps(const QStringList &paths)
{
    for (const QString &path : paths) {
        App app;
        app.isWildcard = path.contains('\n');
        app.appOriginPath = path;
        app.appPath = FileUtil::normalizePath(StringUtil::firstLine(path));

        ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app)) << path.toStdString();
    }
}

QStringList AppListModelTest::modelPaths(Qt::CheckState systemState)
{
    m_model.setFilterValue(AppListModel::FilterSystem, systemState);
    m_model.reset();

    QStringList paths;

    for (int row = 0; row < m_model.rowCount(); ++row) {
        paths << m_model.appRowAt(row).appOriginPath;
    }

    paths.sort();

    return paths;
}

qint64 AppListModelTest::addGroupsApp(const QString &path, quint32 groups)
{
    App app;
    app.appOriginPath = app.appPath = path;
    app.groups = groups;
    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

QVector<qint64> AppListModelTest::filterAppIds(const GroupFilter &filter)
{
    m_model.setGroupFilter(filter);
    m_model.reset();

    QVector<qint64> ids;
    const int count = m_model.rowCount();
    for (int row = 0; row < count; ++row) {
        ids.append(m_model.appRowAt(row).appId);
    }
    return ids;
}

TEST_F(AppListModelTest, systemFilter)
{
    const QString windowsPath = FileUtil::systemWindowsPath();
    ASSERT_FALSE(windowsPath.isEmpty());

    QStringList systemPaths = {
        "System",
        R"(\SvcHost\Dnscache)",
        windowsPath + R"(\explorer.exe)",
        windowsPath.toUpper() + R"(\System32\svchost.exe)",
        R"(%SystemRoot%\System32\telnet.exe)",
        R"(%WinDir%\System32\ftp.exe)",
    };
    QStringList otherPaths = {
        windowsPath + R"(.old\explorer.exe)",
        windowsPath + ".exe",
        R"(C:\Program Files\Test\app.exe)",
        R"(C:\Test\System)",
        R"(C:\Test\svchost\app.exe)",
        R"(%ProgramFiles%\Test\app.exe)",
        R"(%SystemRoot%.old\app.exe)",
        "\nC:\\Test\\**",
    };

    addApps(systemPaths + otherPaths);

    systemPaths.sort();
    otherPaths.sort();

    ASSERT_EQ(modelPaths(Qt::Checked), systemPaths);
    ASSERT_EQ(m_model.appStatesCount().allowed, systemPaths.size());

    ASSERT_EQ(modelPaths(Qt::Unchecked), otherPaths);
    ASSERT_EQ(m_model.appStatesCount().allowed, otherPaths.size());

    ASSERT_EQ(modelPaths(Qt::PartiallyChecked).size(), systemPaths.size() + otherPaths.size());
}

TEST_F(AppListModelTest, clearGroupFilter)
{
    const qint64 app0 = addGroupsApp("c:\\test\\app0.exe", 0);
    const qint64 app1 = addGroupsApp("c:\\test\\app1.exe", 1);
    ASSERT_NE(app0, 0);
    ASSERT_NE(app1, 0);

    ASSERT_FALSE(m_model.hasFilters());

    ASSERT_EQ(filterAppIds({ .includeMask = 1 << 1 }), QVector<qint64> { app1 });
    ASSERT_TRUE(m_model.hasFilters());

    m_model.clearFilters();
    m_model.reset();
    ASSERT_FALSE(m_model.hasFilters());
    ASSERT_EQ(m_model.rowCount(), 2);
}

// The model's SQL is the same as GroupFilter::isMatched()
TEST_F(AppListModelTest, groupFilterMatched)
{
    constexpr int groupsCount = 8; // of 3 Groups: the first ones and the last one

    const auto groupsMask = [](int i) -> quint32 {
        return quint32(i & 0x03) | ((i & 0x04) != 0 ? (quint32(1) << 31) : 0);
    };

    // With No Group
    constexpr int idMasksCount = groupsCount * 2;

    const auto idMask = [&](int i) -> quint64 {
        return (quint64(groupsMask(i >> 1)) << 1) | quint64(i & 0x01);
    };

    QVector<qint64> appIds;
    for (int i = 0; i < groupsCount; ++i) {
        appIds.append(addGroupsApp(QString("c:\\test\\app%1.exe").arg(i), groupsMask(i)));
        ASSERT_NE(appIds.last(), 0);
    }

    m_model.sort(int(AppListColumn::CreationTime), Qt::AscendingOrder);

    for (int i = 0; i < idMasksCount * idMasksCount; ++i) {
        const GroupFilter filter = {
            .includeMask = idMask(i % idMasksCount),
            .excludeMask = idMask(i / idMasksCount),
        };

        QVector<qint64> matchedAppIds;
        for (int j = 0; j < groupsCount; ++j) {
            if (filter.isMatched(groupsMask(j))) {
                matchedAppIds.append(appIds[j]);
            }
        }

        ASSERT_EQ(filterAppIds(filter), matchedAppIds) << i;
    }
}

TEST_F(AppListModelTest, appRowFields)
{
    App app;
    app.appOriginPath = app.appPath = "c:\\test\\app1.exe";
    app.blockOutbound = true;
    app.blockLan = true;
    app.logAllowedConn = false;
    app.ask = true;
    app.groups = 0b101u;
    app.inLimitEnabled = false;
    app.proxyId = 3;
    app.bindId = 4;
    app.filtersText = "tcp(443)";
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), 1);
    ASSERT_TRUE(m_model.appRowAt(0).isOptionsEqual(app));
    ASSERT_TRUE(m_model.appRowAt(0).creatTime.isValid());
}
