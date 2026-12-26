#pragma once

#include <googletest.h>
#include <mocks/mockdrivermanager.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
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

protected:
    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    AppListConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    NiceMock<MockDriverManager> m_driverManager;

    AppListModel m_model;
};

void AppListModelTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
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

TEST_F(AppListModelTest, groupsFilter)
{
    constexpr quint32 g1 = 1u << 0;
    constexpr quint32 g2 = 1u << 1;
    constexpr quint32 g3 = 1u << 2;

    const auto addApp = [&](const char *path, quint32 groups) {
        App app;
        app.appOriginPath = app.appPath = path;
        app.groups = groups;
        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 app0 = addApp("c:\\test\\app0.exe", 0);
    const qint64 app1 = addApp("c:\\test\\app1.exe", g1);
    const qint64 app2 = addApp("c:\\test\\app2.exe", g2);
    const qint64 app12 = addApp("c:\\test\\app12.exe", g1 | g2);
    const qint64 app3 = addApp("c:\\test\\app3.exe", g3);
    ASSERT_NE(app0, 0);
    ASSERT_NE(app1, 0);
    ASSERT_NE(app2, 0);
    ASSERT_NE(app12, 0);
    ASSERT_NE(app3, 0);

    m_model.sort(int(AppListColumn::CreationTime), Qt::AscendingOrder);

    const auto filterAppIds = [&](quint32 includeMask, quint32 excludeMask,
                                      Qt::CheckState noGroup) {
        m_model.setFilterGroups(includeMask, excludeMask, noGroup);
        m_model.reset();

        QVector<qint64> ids;
        const int count = m_model.rowCount();
        for (int row = 0; row < count; ++row) {
            ids.append(m_model.appRowAt(row).appId);
        }
        return ids;
    };

    // Default: all programs
    ASSERT_FALSE(m_model.hasFilters());
    ASSERT_EQ(filterAppIds(0, 0, Qt::PartiallyChecked),
            (QVector<qint64> { app0, app1, app2, app12, app3 }));

    // Include g1
    ASSERT_EQ(filterAppIds(g1, 0, Qt::PartiallyChecked), (QVector<qint64> { app1, app12 }));
    ASSERT_TRUE(m_model.hasFilters());

    // Include g1 or g2
    ASSERT_EQ(filterAppIds(g1 | g2, 0, Qt::PartiallyChecked),
            (QVector<qint64> { app1, app2, app12 }));

    // Include g1, exclude g2
    ASSERT_EQ(filterAppIds(g1, g2, Qt::PartiallyChecked), (QVector<qint64> { app1 }));

    // Exclude g1 only
    ASSERT_EQ(filterAppIds(0, g1, Qt::PartiallyChecked), (QVector<qint64> { app0, app2, app3 }));

    // Include No Group only
    ASSERT_EQ(filterAppIds(0, 0, Qt::Checked), (QVector<qint64> { app0 }));

    // Exclude No Group only
    ASSERT_EQ(filterAppIds(0, 0, Qt::Unchecked), (QVector<qint64> { app1, app2, app12, app3 }));

    // Include g1 and No Group
    ASSERT_EQ(filterAppIds(g1, 0, Qt::Checked), (QVector<qint64> { app0, app1, app12 }));

    // Include g1 and No Group, exclude g2
    ASSERT_EQ(filterAppIds(g1, g2, Qt::Checked), (QVector<qint64> { app0, app1 }));

    // Include g1, exclude No Group
    ASSERT_EQ(filterAppIds(g1, 0, Qt::Unchecked), (QVector<qint64> { app1, app12 }));

    // Clear filters
    m_model.clearFilters();
    m_model.reset();
    ASSERT_FALSE(m_model.hasFilters());
    ASSERT_EQ(m_model.rowCount(), 5);
}
