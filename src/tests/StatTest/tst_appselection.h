#pragma once

#include <QHeaderView>
#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confspeedlimitmanager.h>
#include <form/controls/tableview.h>
#include <manager/translationmanager.h>
#include <model/applistmodel.h>
#include <util/ioc/ioccontainer.h>
#include <util/triggertimer.h>

#include <mocks/mockappinfocache.h>
#include <mocks/mockdrivermanager.h>

class AppSelectionTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    qint64 addApp(const QString &path);

    void selectAll();
    QVector<qint64> selectedIds() const { return m_model.idsByRows(m_view.selectedRows()); }

    void waitUpdated();

    // The rows known to the view
    int viewRowCount() const { return m_view.verticalHeader()->count(); }

protected:
    IocContainer m_ioc;

    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfGroupManager m_confGroupManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfSpeedLimitManager m_confSpeedLimitManager;
    NiceMock<MockAppInfoCache> m_appInfoCache;
    NiceMock<MockDriverManager> m_driverManager;
    TranslationManager m_translationManager;

    AppListModel m_model;
    TableView m_view;

    qint64 m_appId1 = 0;
    qint64 m_appId2 = 0;
    qint64 m_appId3 = 0;
};

void AppSelectionTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfGroupManager>(m_confGroupManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfSpeedLimitManager>(m_confSpeedLimitManager);
    m_ioc.set<AppInfoCache>(m_appInfoCache);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<TranslationManager>(m_translationManager);

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));

    m_confManager.setUp();

    m_appId1 = addApp("c:\\test\\app1.exe");
    m_appId2 = addApp("c:\\test\\app2.exe");
    m_appId3 = addApp("c:\\test\\app3.exe");
    ASSERT_NE(m_appId1, 0);
    ASSERT_NE(m_appId2, 0);
    ASSERT_NE(m_appId3, 0);

    m_model.initialize();
    m_model.sort(int(AppListColumn::CreationTime), Qt::AscendingOrder);

    m_view.setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view.setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view.setModel(&m_model);
    m_view.keepSelectionByIds();

    waitUpdated();
}

qint64 AppSelectionTest::addApp(const QString &path)
{
    App app;
    app.appOriginPath = app.appPath = path;
    app.groups = 1;
    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

void AppSelectionTest::selectAll()
{
    m_view.setCurrentIndex(m_model.index(0, 0));
    m_view.selectAll();
}

void AppSelectionTest::waitUpdated()
{
    // The managers' signals and the model's reset are delayed by the timers
    QTest::qWait(3 * TriggerTimer::DefaultInterval);
}

TEST_F(AppSelectionTest, keepOnGroupFilteredOut)
{
    m_model.setGroupFilter({ .includeMask = 1 << 1 });
    waitUpdated();
    ASSERT_EQ(viewRowCount(), 3);

    selectAll();

    // Another program leaves the filter
    ASSERT_TRUE(m_confAppManager.updateAppsGroup({ m_appId2 }, 1, false));
    waitUpdated();

    ASSERT_EQ(m_model.rowCount(), 2);
    ASSERT_EQ(viewRowCount(), 2);
    ASSERT_EQ(selectedIds(), QVector<qint64>({ m_appId1, m_appId3 }));

    // And comes back
    ASSERT_TRUE(m_confAppManager.updateAppsGroup({ m_appId2 }, 1, true));
    waitUpdated();

    ASSERT_EQ(viewRowCount(), 3);
    ASSERT_EQ(selectedIds(), QVector<qint64>({ m_appId1, m_appId3 }));

    // The list becomes empty
    ASSERT_TRUE(m_confAppManager.updateAppsGroup({ m_appId1, m_appId2, m_appId3 }, 1, false));
    waitUpdated();

    ASSERT_EQ(viewRowCount(), 0);
    ASSERT_TRUE(selectedIds().isEmpty());
}

TEST_F(AppSelectionTest, keepOnAskFilteredOut)
{
    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ m_appId1, m_appId2 }, App::ActionAsk));

    m_model.setFilterValue(AppListModel::FilterAsk, Qt::Checked);
    waitUpdated();
    ASSERT_EQ(viewRowCount(), 2);

    selectAll();

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ m_appId1 }, App::ActionAllow));
    waitUpdated();

    ASSERT_EQ(m_model.rowCount(), 1);
    ASSERT_EQ(viewRowCount(), 1);
    ASSERT_EQ(selectedIds(), QVector<qint64>({ m_appId2 }));
}
