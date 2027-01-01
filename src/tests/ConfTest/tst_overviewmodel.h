#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/publisher.h>
#include <conf/zone.h>
#include <driver/drivercommon.h>
#include <form/overview/overviewmodel.h>
#include <rpc/dnsmanagerrpc.h>
#include <rpc/drivermanagerrpc.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

class OverviewDriverManager : public DriverManagerRpc
{
public:
    // A failed deletion of a Program writes the whole conf
    bool writeApp(QByteArray & /*buf*/, bool /*remove*/) override { return true; }
};

// By the client's managers, which take the service's states
class OverviewModelTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    void setDriverOpened()
    {
        m_driverManager.updateState(/*errorCode=*/0, /*isDeviceOpened=*/true);
    }

    // The failed writes to the absent driver set its error
    bool waitReset(bool driverOpened = true);

    // The types of the items
    QVector<ProblemItem::Type> types() const;

    qint64 addAlertedApp(const QString &path, quint16 trustedPublisherId = 0);
    int addZone(const QString &name, bool enabled = true);
    void setZoneRun(int zoneId, const QDateTime &lastRun, const QDateTime &lastSuccess);

protected:
    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfZoneManager m_confZoneManager;
    DnsManagerRpc m_dnsManager;
    OverviewDriverManager m_driverManager;

    OverviewModel m_model;
    QSignalSpy m_resetSpy { &m_model, &OverviewModel::modelReset };
};

void OverviewModelTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<DnsManager>(m_dnsManager);
    m_ioc.set<DriverManager>(m_driverManager);

    m_confManager.setUp();
    m_confManager.conf().setFilterEnabled(true);

    setDriverOpened();

    m_model.initialize();

    ASSERT_EQ(m_model.rowCount(), 0);
}

bool OverviewModelTest::waitReset(bool driverOpened)
{
    if (driverOpened) {
        setDriverOpened();
    }

    return m_resetSpy.wait();
}

QVector<ProblemItem::Type> OverviewModelTest::types() const
{
    QVector<ProblemItem::Type> list;
    for (const ProblemItem &item : m_model.items()) {
        list.append(item.type);
    }
    return list;
}

qint64 OverviewModelTest::addAlertedApp(const QString &path, quint16 trustedPublisherId)
{
    App app;
    app.alerted = true;
    app.trustPublisher = (trustedPublisherId != 0);
    app.setAction(App::ActionAsk);
    app.publisherId = trustedPublisherId;
    app.appOriginPath = app.appPath = path;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

int OverviewModelTest::addZone(const QString &name, bool enabled)
{
    Zone zone;
    zone.enabled = enabled;
    zone.zoneName = name;
    zone.sourceCode = "text";

    return m_confZoneManager.addOrUpdateZone(zone) ? zone.zoneId : 0;
}

void OverviewModelTest::setZoneRun(
        int zoneId, const QDateTime &lastRun, const QDateTime &lastSuccess)
{
    Zone zone;
    ASSERT_TRUE(m_confZoneManager.loadZoneById(zone, zoneId));

    zone.lastRun = lastRun;
    zone.lastSuccess = lastSuccess;
    ASSERT_TRUE(m_confZoneManager.updateZoneResult(zone));
}

TEST_F(OverviewModelTest, driver)
{
    m_driverManager.updateState(/*errorCode=*/0, /*isDeviceOpened=*/false);
    ASSERT_TRUE(waitReset(/*driverOpened=*/false));
    ASSERT_EQ(types(), QVector { ProblemItem::TypeDriver });
    ASSERT_EQ(m_model.itemAt(0).severity, ProblemItem::SeverityError);

    const QString notInstalledText = m_model.itemAt(0).text;

    m_driverManager.updateState(DriverCommon::driverVersionErrorCode(), /*isDeviceOpened=*/false);
    ASSERT_TRUE(waitReset(/*driverOpened=*/false));
    ASSERT_EQ(types(), QVector { ProblemItem::TypeDriver });
    ASSERT_NE(m_model.itemAt(0).text, notInstalledText);
    ASSERT_TRUE(m_model.itemAt(0).text.contains(m_driverManager.errorMessage()));

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, filter)
{
    m_confManager.conf().setFilterEnabled(false);
    emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::OptEdited);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeFilter });
    ASSERT_EQ(m_model.itemAt(0).severity, ProblemItem::SeverityError);

    m_confManager.conf().setFilterEnabled(true);
    emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::OptEdited);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, dns)
{
    for (int i = 0; i < DnsForwarderStatus::StatusCount; ++i) {
        const auto status = DnsForwarderStatus::Status(i);
        const bool isError = (status != DnsForwarderStatus::StatusOff
                && status != DnsForwarderStatus::StatusStarted
                && status != DnsForwarderStatus::StatusChecking);

        m_dnsManager.updateState({ .status = status });
        m_model.reset();

        ASSERT_EQ(m_model.rowCount(), isError ? 1 : 0) << i;

        if (isError) {
            ASSERT_EQ(m_model.itemAt(0).type, ProblemItem::TypeDns) << i;
            ASSERT_FALSE(m_model.itemAt(0).text.isEmpty()) << i;
        }
    }

    m_dnsManager.updateState({ .status = DnsForwarderStatus::StatusStarted });
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, zones)
{
    const QDateTime now = DateUtil::now();
    const QDateTime old = now.addDays(-1);

    const int notRunId = addZone("NotRun");
    const int disabledId = addZone("Disabled", /*enabled=*/false);
    const int updatedId = addZone("Updated");
    const int failedId = addZone("Failed");
    const int neverId = addZone("Never");
    ASSERT_NE(notRunId, 0);

    setZoneRun(disabledId, now, old);
    setZoneRun(updatedId, now, now);
    setZoneRun(failedId, now, old);
    setZoneRun(neverId, now, {});

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector({ ProblemItem::TypeZone, ProblemItem::TypeZone }));
    ASSERT_EQ(m_model.itemAt(0).zoneId, failedId);
    ASSERT_TRUE(m_model.itemAt(0).text.contains("Failed"));
    ASSERT_TRUE(m_model.itemAt(0).text.contains(DateUtil::localeDateTime(old)));
    ASSERT_EQ(m_model.itemAt(1).zoneId, neverId);

    setZoneRun(failedId, now, now);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeZone });

    ASSERT_TRUE(m_confZoneManager.updateZoneEnabled(neverId, false));
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, alerts)
{
    Publisher publisher = Publisher::knownPublishers().constFirst();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const qint64 appId = addAlertedApp("c:\\test\\app1.exe");
    ASSERT_NE(appId, 0);
    ASSERT_NE(addAlertedApp("c:\\test\\app2.exe"), 0);
    // Alerted in the Programs list only
    ASSERT_NE(addAlertedApp("c:\\test\\app3.exe", publisher.publisherId), 0);

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeAlerts });
    ASSERT_TRUE(m_model.itemAt(0).text.contains("2"));

    ASSERT_TRUE(m_confAppManager.deleteApps({ appId }));
    ASSERT_TRUE(waitReset());
    ASSERT_TRUE(m_model.itemAt(0).text.contains("1"));

    ASSERT_TRUE(m_confAppManager.clearAlerts());
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}
