#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/confmanager.h>
#include <conf/confzonemanager.h>
#include <conf/zone.h>
#include <driver/drivermanager.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

class ConfZoneManagerTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    // The Zone's update: whether its loaded source stays
    bool isSourceKept(Zone &zone);
    // The same for the update during the Zone's run
    bool isSourceKeptByRun(Zone &zone);

    static void setResult(Zone &zone);
    bool isResultKept(const Zone &zone) const;

protected:
    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfZoneManager m_confZoneManager;
    DriverManager m_driverManager { nullptr, /*useDevice=*/false };
};

void ConfZoneManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<DriverManager>(m_driverManager);

    m_confManager.setUp();
}

bool ConfZoneManagerTest::isSourceKept(Zone &zone)
{
    Zone stored;
    EXPECT_TRUE(m_confZoneManager.loadZoneById(stored, zone.zoneId));

    setResult(stored);
    EXPECT_TRUE(m_confZoneManager.updateZoneResult(stored));
    EXPECT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    return isResultKept(zone);
}

bool ConfZoneManagerTest::isSourceKeptByRun(Zone &zone)
{
    Zone running;
    EXPECT_TRUE(m_confZoneManager.loadZoneById(running, zone.zoneId));

    EXPECT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    setResult(running);
    EXPECT_TRUE(m_confZoneManager.updateZoneResult(running));

    return isResultKept(zone);
}

void ConfZoneManagerTest::setResult(Zone &zone)
{
    zone.addressCount = 2;
    zone.textChecksum = "text";
    zone.binChecksum = "bin";
    zone.sourceModTime = DateUtil::now();
}

bool ConfZoneManagerTest::isResultKept(const Zone &zone) const
{
    Zone loaded;
    EXPECT_TRUE(m_confZoneManager.loadZoneById(loaded, zone.zoneId));
    EXPECT_TRUE(loaded.isSourceEqual(zone));

    // The cached addresses stay in any case
    EXPECT_EQ(loaded.addressCount, 2);
    EXPECT_EQ(loaded.binChecksum, "bin");

    EXPECT_EQ(loaded.textChecksum.isEmpty(), loaded.sourceModTime.isNull());

    return !loaded.textChecksum.isEmpty();
}

TEST_F(ConfZoneManagerTest, changedSourceIsReset)
{
    Zone other;
    other.zoneName = "Other";
    other.sourceCode = "text";
    other.textChecksum = "other";

    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(other));
    ASSERT_TRUE(m_confZoneManager.updateZoneResult(other));

    // The rest of the source's fields are null
    Zone zone;
    zone.customUrl = true;
    zone.zoneName = "Zone";
    zone.sourceCode = "json_file";
    zone.url = "C:/test.json";

    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));

    ASSERT_TRUE(isSourceKept(zone));

    // Not of the source
    zone.zoneName = "Renamed";
    zone.enabled = false;
    ASSERT_TRUE(isSourceKept(zone));

    // The empty text is the null one
    zone.formData = "";
    zone.jsonFilter = "";
    zone.textInline = "";
    ASSERT_TRUE(isSourceKept(zone));

    zone.jsonFilter = "a.b";
    ASSERT_FALSE(isSourceKept(zone));
    ASSERT_TRUE(isSourceKept(zone));

    zone.jsonFilter = {};
    ASSERT_FALSE(isSourceKept(zone));

    zone.sourceCode = "host_file";
    ASSERT_FALSE(isSourceKept(zone));

    zone.url = "C:/test.txt";
    ASSERT_FALSE(isSourceKept(zone));

    zone.formData = "a=b";
    ASSERT_FALSE(isSourceKept(zone));

    zone.textInline = "1.1.1.1";
    ASSERT_FALSE(isSourceKept(zone));

    zone.customUrl = false;
    ASSERT_FALSE(isSourceKept(zone));

    // The other Zone isn't touched
    Zone loaded;
    ASSERT_TRUE(m_confZoneManager.loadZoneById(loaded, other.zoneId));
    ASSERT_EQ(loaded.textChecksum, "other");
}

TEST_F(ConfZoneManagerTest, sourceChangedDuringRunIsReset)
{
    Zone zone;
    zone.customUrl = true;
    zone.zoneName = "Zone";
    zone.sourceCode = "file";
    zone.url = "C:/test.txt";

    ASSERT_TRUE(m_confZoneManager.addOrUpdateZone(zone));
    ASSERT_TRUE(isSourceKeptByRun(zone));

    // Not of the source
    zone.zoneName = "Renamed";
    zone.enabled = false;
    ASSERT_TRUE(isSourceKeptByRun(zone));

    zone.sourceCode = "host_file";
    ASSERT_FALSE(isSourceKeptByRun(zone));

    zone.url = "C:/test2.txt";
    ASSERT_FALSE(isSourceKeptByRun(zone));

    // The next run is of the changed source
    ASSERT_TRUE(isSourceKeptByRun(zone));
}
