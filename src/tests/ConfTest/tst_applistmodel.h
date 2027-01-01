#pragma once

#include <QTemporaryDir>

#include <numeric>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfomanager.h>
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

TEST_F(AppListModelTest, clearFiltersKeepsGroupFilter)
{
    const qint64 app0 = addGroupsApp("c:\\test\\app0.exe", 0);
    const qint64 app1 = addGroupsApp("c:\\test\\app1.exe", 1);
    ASSERT_NE(app0, 0);
    ASSERT_NE(app1, 0);

    ASSERT_FALSE(m_model.hasFilters());

    ASSERT_EQ(filterAppIds({ .includeMask = 1 << 1 }), QVector<qint64> { app1 });
    ASSERT_FALSE(m_model.hasFilters());

    m_model.setFilterValue(AppListModel::FilterAlerted, Qt::Checked);
    ASSERT_TRUE(m_model.hasFilters());

    m_model.clearFilters();
    m_model.reset();
    ASSERT_FALSE(m_model.hasFilters());
    ASSERT_EQ(m_model.rowCount(), 1);

    m_model.setGroupFilter({});
    m_model.reset();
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

TEST_F(AppListModelTest, rowsById)
{
    constexpr int appsCount = 6;

    // The names' order is the reverse one of the ids
    QVector<qint64> appIds;
    for (int i = 0; i < appsCount; ++i) {
        App app;
        app.appOriginPath = app.appPath = QString("c:\\test\\app%1.exe").arg(i);
        app.appName = QString("Name%1 %2").arg(appsCount - i).arg(i % 2 ? "Odd" : "Even");
        app.blocked = (i == 0);
        app.ask = (i == 1);
        app.fileSnapshot = {
            .version = QString("1.%1").arg(i),
            .hash = QByteArray(32, 'h'),
        };

        ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
        appIds.append(app.appId);
    }
    ASSERT_TRUE(m_confAppManager.addAlertedApp(appIds[2]));

    const auto checkRows = [&](const QVector<qint64> &expectedIds) {
        m_model.reset();
        ASSERT_EQ(m_model.rowCount(), expectedIds.size());

        for (int row = 0; row < expectedIds.size(); ++row) {
            const AppRow &appRow = m_model.appRowAt(row);
            const App app = m_confAppManager.appById(expectedIds[row]);

            ASSERT_EQ(appRow.appId, app.appId) << row;
            ASSERT_TRUE(appRow.isNameEqual(app)) << row;
            ASSERT_TRUE(appRow.isOptionsEqual(app)) << row;
            ASSERT_EQ(appRow.alerted, app.alerted) << row;
            ASSERT_FALSE(appRow.fileSnapshot.isEmpty()) << row;
            ASSERT_EQ(appRow.fileSnapshot, app.fileSnapshot) << row;
            ASSERT_TRUE(appRow.creatTime.isValid()) << row;
        }
    };

    // Sort
    QVector<int> rows(appsCount);
    std::iota(rows.begin(), rows.end(), 0);

    for (int column = 0; column < m_model.columnCount(); ++column) {
        for (const auto order : { Qt::AscendingOrder, Qt::DescendingOrder }) {
            SCOPED_TRACE(column);
            m_model.sort(column, order);
            checkRows(m_model.idsByRows(rows));
        }
    }

    const QVector<qint64> reversedIds(appIds.crbegin(), appIds.crend());

    m_model.sort(int(AppListColumn::Name), Qt::AscendingOrder);
    checkRows(reversedIds);

    m_model.setSortState(AppListModel::SortAlerted);
    ASSERT_EQ(m_model.idsByRows({ 0 }), QVector<qint64> { appIds[2] });
    m_model.setSortState(AppListModel::SortNone);

    // Counts
    const AppStatesCount count = m_model.appStatesCount();
    ASSERT_EQ(count.allowed, appsCount - 2);
    ASSERT_EQ(count.blocked, 1);
    ASSERT_EQ(count.asked, 1);
    ASSERT_EQ(count.alerted, 1);

    // Filter
    m_model.setFilterValue(AppListModel::FilterAlerted, Qt::Checked);
    checkRows({ appIds[2] });
    m_model.clearFilters();

    // Search
    m_model.setTextFilter("odd");
    checkRows({ appIds[5], appIds[3], appIds[1] });

    m_model.setTextFilter("/app[04]\\.exe");
    checkRows({ appIds[4], appIds[0] });
}

// The asked Programs aren't the allowed ones
TEST_F(AppListModelTest, sortStates)
{
    const auto addActionApp = [&](const QString &name, App::Action action) -> qint64 {
        App app;
        app.appOriginPath = app.appPath = QString("c:\\test\\%1.exe").arg(name);
        app.appName = name;
        app.setAction(action);
        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 askedId = addActionApp("a", App::ActionAsk);
    const qint64 blockedId = addActionApp("b", App::ActionBlock);
    const qint64 allowedId = addActionApp("c", App::ActionAllow);
    ASSERT_NE(askedId, 0);
    ASSERT_NE(blockedId, 0);
    ASSERT_NE(allowedId, 0);

    const QVector<int> rows = { 0, 1, 2 };

    m_model.sort(int(AppListColumn::Name), Qt::AscendingOrder);

    m_model.setSortState(AppListModel::SortAllowed);
    ASSERT_EQ(m_model.idsByRows(rows), QVector<qint64>({ allowedId, askedId, blockedId }));

    m_model.setSortState(AppListModel::SortBlocked);
    ASSERT_EQ(m_model.idsByRows(rows), QVector<qint64>({ blockedId, askedId, allowedId }));

    m_model.setSortState(AppListModel::SortAsked);
    ASSERT_EQ(m_model.idsByRows(rows), QVector<qint64>({ askedId, blockedId, allowedId }));
}

// The Programs without a publisher are the last ones by both orders
TEST_F(AppListModelTest, sortByPublisher)
{
    const auto addPublisherApp = [&](const QString &name) -> qint64 {
        App app;
        app.appOriginPath = app.appPath = QString("c:\\test\\%1.exe").arg(name);
        app.appName = name;

        if (!name.isEmpty()) {
            Publisher publisher;
            publisher.signer = "CN=" + name;
            publisher.name = name;
            publisher.roots = { QString(40, 'A') };

            if (!m_confPublisherManager.addPublisher(publisher))
                return 0;

            app.trustPublisher = true;
            app.setAction(App::ActionAsk);
            app.publisherId = publisher.publisherId;
        }

        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 betaId = addPublisherApp("beta");
    const qint64 noneId = addPublisherApp({});
    const qint64 alphaId = addPublisherApp("Alpha");
    ASSERT_NE(betaId, 0);
    ASSERT_NE(noneId, 0);
    ASSERT_NE(alphaId, 0);

    const QVector<int> rows = { 0, 1, 2 };

    m_model.sort(int(AppListColumn::Publisher), Qt::AscendingOrder);
    ASSERT_EQ(m_model.idsByRows(rows), QVector<qint64>({ alphaId, betaId, noneId }));

    m_model.sort(int(AppListColumn::Publisher), Qt::DescendingOrder);
    ASSERT_EQ(m_model.idsByRows(rows), QVector<qint64>({ betaId, alphaId, noneId }));
}

// The file's last result is shown, it isn't checked by the column
TEST_F(AppListModelTest, virusTotalColumn)
{
    Q_INIT_RESOURCE(appinfo_migrations);

    AppInfoManager appInfoManager(":memory:");
    AppInfoCache appInfoCache;
    m_ioc.set<AppInfoManager>(appInfoManager);
    m_ioc.set<AppInfoCache>(appInfoCache);
    appInfoCache.setUp();

    const QString filePath = FileUtil::normalizePath(m_tempDir.filePath("app.exe"));
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));

    addApps({ filePath, "\n" + FileUtil::normalizePath(m_tempDir.filePath("*.exe")) });

    m_model.sort(int(AppListColumn::CreationTime), Qt::AscendingOrder);
    ASSERT_EQ(m_model.rowCount(), 2);

    const auto columnData = [&](int row, int role) {
        return m_model.index(row, int(AppListColumn::VirusTotal)).data(role);
    };

    const auto saveReport = [&](int maliciousCount, qint64 checkTime) {
        AppInfo appInfo;
        appInfoManager.loadContentHash(filePath, appInfo);
        appInfoManager.saveVirusTotalReport(filePath, appInfo.contentHash,
                { .status = VirusTotalReport::StatusFound,
                        .maliciousCount = quint16(maliciousCount),
                        .totalCount = 72,
                        .checkTime = checkTime });
    };

    // Not checked
    ASSERT_TRUE(columnData(0, Qt::DisplayRole).toString().isEmpty());
    ASSERT_TRUE(columnData(0, Qt::ToolTipRole).toString().isEmpty());

    saveReport(0, /*checkTime=*/200);
    ASSERT_EQ(columnData(0, Qt::DisplayRole).toString(), "0/72");

    saveReport(3, /*checkTime=*/300);
    ASSERT_EQ(columnData(0, Qt::DisplayRole).toString(), "3/72");
    ASSERT_TRUE(columnData(0, Qt::ToolTipRole).toString().startsWith("Flagged by 3 of 72"));

    // The wildcard has no file
    ASSERT_TRUE(columnData(1, Qt::DisplayRole).toString().isEmpty());

    // Not sortable
    m_model.sort(int(AppListColumn::VirusTotal), Qt::DescendingOrder);
    ASSERT_EQ(m_model.sortedColumn(), AppListColumn::CreationTime);
    ASSERT_EQ(m_model.sortOrder(), Qt::AscendingOrder);

    appInfoCache.tearDown();
}

// The publisher's Program isn't an asked one, while the publisher is trusted
TEST_F(AppListModelTest, trustedPublisherAsk)
{
    Publisher publisher;
    publisher.signer = "CN=Test";
    publisher.name = "Test";
    publisher.roots = { QString(40, 'A') };
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    const auto addAskedApp = [&](const QString &name, bool trustPublisher) -> qint64 {
        App app;
        app.trustPublisher = trustPublisher;
        app.setAction(App::ActionAsk);
        app.publisherId = publisher.publisherId;
        app.appOriginPath = app.appPath = QString("c:\\test\\%1.exe").arg(name);
        app.appName = name;

        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const qint64 trustedId = addAskedApp("a", /*trustPublisher=*/true);
    const qint64 askedId = addAskedApp("b", /*trustPublisher=*/false);

    ASSERT_TRUE(m_confAppManager.appById(trustedId).publisherAllowed);
    ASSERT_FALSE(m_confAppManager.appById(askedId).publisherAllowed);

    m_model.setFilterValue(AppListModel::FilterAsk, Qt::Checked);
    ASSERT_EQ(m_model.rowCount(), 1);
    ASSERT_EQ(m_model.idsByRows({ 0 }), QVector<qint64>({ askedId }));

    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisher.publisherId, false));
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), 2);
    ASSERT_EQ(m_model.idsByRows({ 0, 1 }), QVector<qint64>({ trustedId, askedId }));
    ASSERT_FALSE(m_model.appRowAt(0).publisherAllowed);
}
