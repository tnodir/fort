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
