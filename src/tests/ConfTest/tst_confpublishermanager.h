#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <inifilesettings.h>
#include <mocks/mockdrivermanager.h>

#include <sqlite/dbquery.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/conftimeperiodmanager.h>
#include <conf/publisher.h>
#include <control/command/controlcommandsimulate.h>
#include <driver/drivermanager.h>
#include <manager/envmanager.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

class ConfPublisherManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    Publisher testPublisher() const;
    QVector<quint16> trustedPublisherIds();
    int trustedPublishersCount();
    bool hasPublisher(quint16 publisherId);
    qint64 addPublisherApp(const QString &path, quint16 publisherId);

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfBindManager m_confBindManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfTimePeriodManager m_confTimePeriodManager;
    EnvManager m_envManager;
    NiceMock<MockDriverManager> m_driverManager;
};

void ConfPublisherManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfBindManager>(m_confBindManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfTimePeriodManager>(m_confTimePeriodManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<EnvManager>(m_envManager);

    m_confManager.setUp();
    m_confPublisherManager.setUp();

    ON_CALL(m_driverManager, writeApp).WillByDefault(Return(true));
}

void ConfPublisherManagerTest::TearDown() { }

Publisher ConfPublisherManagerTest::testPublisher() const
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    publisher.name = "Test";
    publisher.roots = { "0123456789ABCDEF0123456789ABCDEF01234567" };
    return publisher;
}

QVector<quint16> ConfPublisherManagerTest::trustedPublisherIds()
{
    QVector<quint16> list;
    m_confPublisherManager.walkTrustedPublishers([&](quint16 publisherId) {
        list.append(publisherId);
        return true;
    });
    return list;
}

int ConfPublisherManagerTest::trustedPublishersCount()
{
    return DbQuery(m_confManager.sqliteDb())
            .sql("SELECT COUNT(*) FROM trusted_publisher;")
            .execute()
            .toInt();
}

bool ConfPublisherManagerTest::hasPublisher(quint16 publisherId)
{
    return !m_confPublisherManager.publisherTextById(publisherId).isEmpty();
}

qint64 ConfPublisherManagerTest::addPublisherApp(const QString &path, quint16 publisherId)
{
    App app;
    app.alerted = true;
    app.trustPublisher = true;
    app.setAction(App::ActionAsk);
    app.publisherId = publisherId;
    app.appOriginPath = app.appPath = path;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

// The known publishers are added at the start, disabled
TEST_F(ConfPublisherManagerTest, knownPublishers)
{
    const QVector<Publisher> knownPublishers = Publisher::knownPublishers();

    const auto checkKnownPublishers = [&] {
        const QVector<Publisher> publishers = m_confPublisherManager.publishers();
        ASSERT_EQ(publishers.size(), knownPublishers.size());

        for (const Publisher &known : knownPublishers) {
            const Publisher publisher = m_confPublisherManager.publisherBySigner(known.signer);
            ASSERT_TRUE(publisher.isValid());
            ASSERT_EQ(publisher.roots, known.roots);
            ASSERT_TRUE(Publisher::isKnownSigner(known.signer));
        }

        ASSERT_EQ(trustedPublishersCount(), knownPublishers.size());
        ASSERT_TRUE(trustedPublisherIds().isEmpty());
    };

    checkKnownPublishers();

    // The next start keeps them, also their enabled state
    const quint16 publisherId =
            m_confPublisherManager.publisherBySigner(knownPublishers.constFirst().signer)
                    .publisherId;
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisherId, true));

    m_confPublisherManager.setUp();

    ASSERT_EQ(m_confPublisherManager.publishers().size(), knownPublishers.size());
    ASSERT_EQ(trustedPublisherIds(), QVector<quint16> { publisherId });

    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisherId, false));
    checkKnownPublishers();

    // A known publisher can't be deleted
    ASSERT_FALSE(m_confPublisherManager.deleteTrustedPublisher(publisherId));
    ASSERT_TRUE(hasPublisher(publisherId));
    ASSERT_EQ(trustedPublishersCount(), knownPublishers.size());

    ASSERT_FALSE(Publisher::isKnownSigner(testPublisher().signer));

    // The next start appends the missing roots
    constexpr char userRoot[] = "0123456789ABCDEF0123456789ABCDEF01234567";
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("UPDATE publisher SET roots = ?2 WHERE publisher_id = ?1;")
                    .vars({ publisherId, userRoot })
                    .executeOk());

    m_confPublisherManager.clearCache();
    m_confPublisherManager.setUp();

    QStringList roots = { userRoot };
    roots.append(knownPublishers.constFirst().roots);
    ASSERT_EQ(m_confPublisherManager.publisherBySigner(knownPublishers.constFirst().signer).roots,
            roots);
}

// Microsoft's programs have one more root than the Windows files
TEST_F(ConfPublisherManagerTest, knownPublisherGroups)
{
    const QString root2011 = "8F43288AD272F3103B6FB1428485EA3014C0BCFE";

    const auto windowsPublishers = Publisher::knownPublishers(Publisher::KnownWindows);
    ASSERT_EQ(windowsPublishers.size(), 2);

    for (const Publisher &known : windowsPublishers) {
        ASSERT_FALSE(known.hasRoot(root2011));
        ASSERT_EQ(Publisher::knownSignerRoots(known.signer), known.roots);
    }

    const auto microsoftPublishers = Publisher::knownPublishers(Publisher::KnownMicrosoft);
    ASSERT_EQ(microsoftPublishers.size(), 1);

    const Publisher &microsoft = microsoftPublishers.constFirst();
    ASSERT_EQ(microsoft.name, "Microsoft Corporation");
    ASSERT_TRUE(microsoft.hasRoot(root2011));
    ASSERT_TRUE(microsoft.hasRoots(windowsPublishers.constFirst().roots));
    ASSERT_EQ(Publisher::knownSignerRoots(microsoft.signer), microsoft.roots);
}

// The publisher trusted by the user before it became a known one stays trusted
TEST_F(ConfPublisherManagerTest, knownPublisherTrustedBefore)
{
    Publisher publisher = Publisher::knownPublishers(Publisher::KnownMicrosoft).constFirst();
    const QStringList roots = publisher.roots;

    publisher = m_confPublisherManager.publisherBySigner(publisher.signer);
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisher.publisherId, true));
    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("UPDATE publisher SET roots = ?2 WHERE publisher_id = ?1;")
                    .vars({ publisher.publisherId, roots.constLast() })
                    .executeOk());

    m_confPublisherManager.clearCache();
    m_confPublisherManager.setUp();

    ASSERT_EQ(trustedPublisherIds(), QVector<quint16> { publisher.publisherId });

    publisher = m_confPublisherManager.publisherBySigner(publisher.signer);
    ASSERT_TRUE(publisher.hasRoots(roots));
}

// An imported backup may have a known publisher, which only its Programs require
TEST_F(ConfPublisherManagerTest, knownPublisherImported)
{
    const Publisher known = Publisher::knownPublishers(Publisher::KnownMicrosoft).constFirst();
    const quint16 publisherId = m_confPublisherManager.publisherBySigner(known.signer).publisherId;

    ASSERT_TRUE(DbQuery(m_confManager.sqliteDb())
                    .sql("DELETE FROM trusted_publisher WHERE publisher_id = ?1;")
                    .vars({ publisherId })
                    .executeOk());

    const QSignalSpy spy(&m_confPublisherManager, &ConfPublisherManager::publishersChanged);

    emit m_confManager.imported();

    ASSERT_EQ(spy.count(), 1);
    ASSERT_EQ(trustedPublisherIds(), QVector<quint16>());

    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisherId, true));
    ASSERT_EQ(trustedPublisherIds(), QVector<quint16> { publisherId });
}

// The existing signers' saves and the known publishers' setup don't take the next ids
TEST_F(ConfPublisherManagerTest, keepNextPublisherId)
{
    const auto nextPublisherId = [&] {
        Publisher publisher;
        publisher.signer = QString("CN=Next %1").arg(m_confPublisherManager.publishers().size());
        publisher.roots = testPublisher().roots;

        return m_confPublisherManager.addPublisher(publisher) ? publisher.publisherId : 0;
    };

    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const quint16 nextId = publisher.publisherId + 1;

    for (int i = 0; i < 3; ++i) {
        Publisher samePublisher = testPublisher();
        ASSERT_TRUE(m_confPublisherManager.addPublisher(samePublisher));
        ASSERT_EQ(samePublisher.publisherId, publisher.publisherId);

        ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(samePublisher));
        ASSERT_EQ(samePublisher.publisherId, publisher.publisherId);

        m_confPublisherManager.setUp();
    }

    ASSERT_EQ(nextPublisherId(), nextId);
}

TEST_F(ConfPublisherManagerTest, addTrustedPublisher)
{
    QSignalSpy spy(&m_confPublisherManager, &ConfPublisherManager::publishersChanged);

    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));
    ASSERT_TRUE(publisher.isValid());
    ASSERT_EQ(spy.count(), 1);

    const quint16 publisherId = publisher.publisherId;
    ASSERT_EQ(trustedPublisherIds(), QVector<quint16> { publisherId });

    // Disabled
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisherId, false));
    ASSERT_TRUE(trustedPublisherIds().isEmpty());
    ASSERT_EQ(spy.count(), 2);

    // Added again: the same publisher, enabled
    Publisher samePublisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(samePublisher));
    ASSERT_EQ(samePublisher.publisherId, publisherId);
    ASSERT_EQ(trustedPublisherIds(), QVector<quint16> { publisherId });

    // A publisher's deletion keeps the trusted one
    ASSERT_TRUE(m_confPublisherManager.deletePublisher(publisherId));
    ASSERT_TRUE(hasPublisher(publisherId));
    ASSERT_EQ(spy.count(), 3);

    // Deleted with its unused publisher
    ASSERT_TRUE(m_confPublisherManager.deleteTrustedPublisher(publisherId));
    ASSERT_TRUE(trustedPublisherIds().isEmpty());
    ASSERT_FALSE(hasPublisher(publisherId));
    ASSERT_EQ(spy.count(), 4);
}

TEST_F(ConfPublisherManagerTest, publishersChanged)
{
    QSignalSpy spy(&m_confPublisherManager, &ConfPublisherManager::publishersChanged);

    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));
    ASSERT_EQ(spy.count(), 1);

    ASSERT_TRUE(m_confPublisherManager.deletePublisher(publisher.publisherId));
    ASSERT_FALSE(hasPublisher(publisher.publisherId));
    ASSERT_EQ(spy.count(), 2);

    // Nothing deleted
    ASSERT_TRUE(m_confPublisherManager.deletePublisher(publisher.publisherId));
    ASSERT_EQ(spy.count(), 2);
}

// A mask's publisher stays after the trust's deletion
TEST_F(ConfPublisherManagerTest, deleteTrustedPublisherOfApp)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    App app;
    app.isWildcard = true;
    app.trustPublisher = true;
    app.setAction(App::ActionAsk);
    app.appOriginPath = "C:\\test\\**";
    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    ASSERT_TRUE(m_confPublisherManager.deleteTrustedPublisher(publisher.publisherId));
    ASSERT_TRUE(m_confAppManager.appById(app.appId).trustPublisher);
    ASSERT_TRUE(trustedPublisherIds().isEmpty());
    ASSERT_TRUE(hasPublisher(publisher.publisherId));
    ASSERT_EQ(m_confAppManager.appById(app.appId).publisherId, publisher.publisherId);
}

// The Programs by the publisher are kept without the trust: asked, of no publisher when it's
// deleted
TEST_F(ConfPublisherManagerTest, resetPublisherApps)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    const quint16 publisherId = publisher.publisherId;
    const qint64 appId = addPublisherApp("C:\\test\\app.exe", publisherId);

    ASSERT_TRUE(m_confPublisherManager.isPublisherTrusted(publisherId));
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(publisherId, false));
    ASSERT_FALSE(m_confPublisherManager.isPublisherTrusted(publisherId));

    App app = m_confAppManager.appById(appId);
    ASSERT_TRUE(app.trustPublisher);
    ASSERT_EQ(app.publisherId, publisherId);

    ASSERT_TRUE(m_confPublisherManager.deleteTrustedPublisher(publisherId));

    app = m_confAppManager.appById(appId);
    ASSERT_EQ(app.action(), App::ActionAsk);
    ASSERT_FALSE(app.trustPublisher);
    ASSERT_EQ(app.publisherId, 0);
    ASSERT_TRUE(app.checkFileChanges);
    ASSERT_FALSE(app.alerted);

    ASSERT_FALSE(hasPublisher(publisherId));
}

// The user's action ends the trust, the other edits keep it
TEST_F(ConfPublisherManagerTest, editPublisherApps)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    QVector<qint64> appIds;
    for (const char *name : { "group", "edited", "asked", "timer", "allowed" }) {
        appIds << addPublisherApp(QString("C:\\test\\%1.exe").arg(name), publisher.publisherId);
    }

    const auto isTrustPublisher = [&](int index) {
        return m_confAppManager.appById(appIds[index]).trustPublisher;
    };

    ASSERT_TRUE(m_confAppManager.updateAppsGroup({ appIds[0] }, 1, true));
    ASSERT_TRUE(isTrustPublisher(0));

    App app = m_confAppManager.appById(appIds[1]);
    app.blockInet = true;
    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_TRUE(isTrustPublisher(1));

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appIds[2] }, App::ActionAsk));
    ASSERT_FALSE(isTrustPublisher(2));

    ASSERT_TRUE(m_confAppManager.updateAppsTimer({ appIds[3] }, 10));
    ASSERT_FALSE(isTrustPublisher(3));

    app = m_confAppManager.appById(appIds[4]);
    app.setAction(App::ActionAllow);
    ASSERT_TRUE(m_confAppManager.updateApp(app));
    ASSERT_FALSE(isTrustPublisher(4));

    // The publisher is kept only with the trust, the file's changes are checked instead
    for (const int index : { 2, 3, 4 }) {
        ASSERT_EQ(m_confAppManager.appById(appIds[index]).publisherId, 0);
    }
    ASSERT_TRUE(m_confAppManager.appById(appIds[2]).checkFileChanges);
    ASSERT_TRUE(m_confAppManager.appById(appIds[3]).checkFileChanges);
}

// The end of the time ends the trust as the user's action, the unused publisher is deleted
TEST_F(ConfPublisherManagerTest, endPublisherAppTrust)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const auto addTrustedApp = [&](const QString &path, const QDateTime &scheduleTime = {}) {
        App app;
        app.trustPublisher = true;
        app.setAction(App::ActionAsk);
        app.appOriginPath = app.appPath = path;
        app.publisherId = publisher.publisherId;
        app.checkFileChanges = false;
        app.scheduleAction = App::ActionBlock;
        app.scheduleTime = scheduleTime;
        return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
    };

    const auto checkReset = [&](qint64 appId) {
        const App app = m_confAppManager.appById(appId);
        ASSERT_FALSE(app.trustPublisher);
        ASSERT_EQ(app.publisherId, 0);
        ASSERT_TRUE(app.checkFileChanges);
    };

    const qint64 timedAppId = addTrustedApp("C:\\test\\timed.exe", DateUtil::now());
    const qint64 appId = addTrustedApp("C:\\test\\app.exe");
    ASSERT_NE(timedAppId, 0);
    ASSERT_NE(appId, 0);

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ appId }, App::ActionAllow));
    checkReset(appId);
    ASSERT_TRUE(hasPublisher(publisher.publisherId));

    ASSERT_TRUE(QTest::qWaitFor(
            [&] { return m_confAppManager.appById(timedAppId).action() == App::ActionBlock; },
            3000));
    checkReset(timedAppId);
    ASSERT_FALSE(hasPublisher(publisher.publisherId));
}

// A mask requires its publisher in any action, its trust is kept for the Ask one
TEST_F(ConfPublisherManagerTest, editPublisherMask)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    App app;
    app.isWildcard = true;
    app.trustPublisher = true;
    app.setAction(App::ActionAsk);
    app.appOriginPath = "C:\\test\\**";
    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    const auto checkMask = [&](App::Action action) {
        const App savedApp = m_confAppManager.appById(app.appId);

        ASSERT_EQ(savedApp.action(), action);
        ASSERT_TRUE(savedApp.trustPublisher);
        ASSERT_EQ(savedApp.publisherId, publisher.publisherId);
    };

    ASSERT_TRUE(m_confAppManager.updateAppsBlocked({ app.appId }, App::ActionBlock));
    checkMask(App::ActionBlock);

    ASSERT_TRUE(m_confAppManager.updateAppsTimer({ app.appId }, 10));
    checkMask(App::ActionAllow);

    // To an exact path
    app.isWildcard = false;
    app.setAction(App::ActionAllow);
    app.appOriginPath = app.appPath = "C:\\test\\app.exe";
    ASSERT_TRUE(m_confAppManager.updateApp(app));

    const App exactApp = m_confAppManager.appById(app.appId);
    ASSERT_FALSE(exactApp.trustPublisher);
    ASSERT_EQ(exactApp.publisherId, 0);
}

// The publisher, to which no Program or trust refers anymore, is deleted
TEST_F(ConfPublisherManagerTest, deleteUnusedPublishers)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    App app;
    app.appOriginPath = app.appPath = "C:\\test\\app.exe";
    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    // As the client's updateApp() calls it by the RPC
    app.publisherId = 0;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app, /*onlyUpdate=*/true));
    ASSERT_FALSE(hasPublisher(publisher.publisherId));

    // The known publishers are trusted
    ASSERT_EQ(m_confPublisherManager.publishers().size(), Publisher::knownPublishers().size());
}

// No file is of a publisher without a root: it isn't saved
TEST_F(ConfPublisherManagerTest, publisherWithoutRoot)
{
    const Publisher publisher = testPublisher();

    for (const QStringList &roots : { QStringList(), QStringList({ QString() }) }) {
        Publisher rootless = publisher;
        rootless.roots = roots;

        ASSERT_FALSE(m_confPublisherManager.addPublisher(rootless));
        ASSERT_FALSE(m_confPublisherManager.addTrustedPublisher(rootless));
        ASSERT_FALSE(m_confPublisherManager.publisherBySigner(publisher.signer).isValid());
    }

    // The known signer's file without a root isn't its
    Publisher known = publisher;
    ASSERT_TRUE(m_confPublisherManager.addPublisher(known));
    ASSERT_FALSE(m_confPublisherManager.isAnotherRoot(known));

    Publisher rootless = publisher;
    rootless.roots = { QString() };
    ASSERT_TRUE(m_confPublisherManager.isAnotherRoot(rootless));
    ASSERT_FALSE(m_confPublisherManager.addPublisher(rootless));
    ASSERT_EQ(m_confPublisherManager.publisherBySigner(publisher.signer).roots, publisher.roots);
}

// The roots' removal: not of the last one
TEST_F(ConfPublisherManagerTest, removePublisherRoots)
{
    const QString root = testPublisher().roots.constFirst();
    const QString otherRoot = "89ABCDEF0123456789ABCDEF0123456789ABCDEF";

    Publisher publisher = testPublisher();
    publisher.roots.append(otherRoot);
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(publisher));

    ASSERT_TRUE(publisher.isRootRemovable(root));
    ASSERT_TRUE(publisher.isRootRemovable(otherRoot));

    // Cache the signer
    ASSERT_EQ(m_confPublisherManager.publisherBySigner(publisher.signer).roots.size(), 2);

    QSignalSpy spy(&m_confPublisherManager, &ConfPublisherManager::publishersChanged);

    publisher.removeRoots({ otherRoot });
    ASSERT_TRUE(m_confPublisherManager.updatePublisherRoots(publisher));
    ASSERT_EQ(
            m_confPublisherManager.publisherBySigner(publisher.signer).roots, QStringList { root });
    ASSERT_EQ(spy.count(), 1);

    // The removed root's file isn't the publisher's
    Publisher filePublisher = testPublisher();
    filePublisher.roots = { otherRoot };
    ASSERT_TRUE(m_confPublisherManager.isAnotherRoot(filePublisher));

    // The last root
    ASSERT_FALSE(publisher.isRootRemovable(root));

    publisher.removeRoots({ root });
    ASSERT_FALSE(m_confPublisherManager.updatePublisherRoots(publisher));
    ASSERT_EQ(
            m_confPublisherManager.publisherBySigner(publisher.signer).roots, QStringList { root });

    // An unknown publisher
    publisher = testPublisher();
    ASSERT_FALSE(m_confPublisherManager.updatePublisherRoots(publisher));
    ASSERT_EQ(spy.count(), 1);
}

// The known publishers keep their built-in roots
TEST_F(ConfPublisherManagerTest, removeKnownPublisherRoots)
{
    const Publisher known = Publisher::knownPublishers().constFirst();
    const QString userRoot = testPublisher().roots.constFirst();

    Publisher publisher = known;
    publisher.roots = { userRoot };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));
    ASSERT_EQ(publisher.roots.size(), known.roots.size() + 1);

    ASSERT_TRUE(publisher.isRootRemovable(userRoot));

    for (const QString &root : known.roots) {
        ASSERT_FALSE(publisher.isRootRemovable(root));

        Publisher rootless = publisher;
        rootless.removeRoots({ root });
        ASSERT_FALSE(m_confPublisherManager.updatePublisherRoots(rootless));

        // By the saved signer
        rootless.signer = testPublisher().signer;
        ASSERT_FALSE(m_confPublisherManager.updatePublisherRoots(rootless));
    }

    ASSERT_EQ(m_confPublisherManager.publisherBySigner(known.signer).roots, publisher.roots);

    publisher.removeRoots({ userRoot });
    ASSERT_TRUE(m_confPublisherManager.updatePublisherRoots(publisher));
    ASSERT_EQ(m_confPublisherManager.publisherBySigner(known.signer).roots, known.roots);
}

TEST_F(ConfPublisherManagerTest, publisherNameWithOrg)
{
    Publisher publisher = testPublisher();
    ASSERT_EQ(publisher.nameWithOrg(), "Test (Test Inc, US)");

    // The quoted values
    publisher.signer = R"(CN="Test, C=RU", O="Test ""A"", Inc.", C=US)";
    ASSERT_EQ(publisher.nameWithOrg(), R"(Test (Test "A", Inc., US))");

    publisher.signer = "CN=Test, C=US";
    ASSERT_EQ(publisher.nameWithOrg(), "Test (US)");

    publisher.signer = "CN=Test";
    ASSERT_EQ(publisher.nameWithOrg(), "Test");
}

// The publishers of the same name are shown with their O and C
TEST_F(ConfPublisherManagerTest, samePublisherNames)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));
    ASSERT_EQ(m_confPublisherManager.publisherTextById(publisher.publisherId), "Test");

    // A file's publisher not known yet
    Publisher other = testPublisher();
    other.signer = "CN=TEST, O=Other, C=DE";
    other.name = "TEST";

    ASSERT_EQ(m_confPublisherManager.publisherText(other), "TEST (Other, DE)");
    ASSERT_EQ(m_confPublisherManager.publisherText(publisher), "Test");
    ASSERT_EQ(m_confPublisherManager.publisherText(publisher, other), "Test (Test Inc, US)");

    // The same signer's file
    ASSERT_EQ(m_confPublisherManager.publisherText(publisher, publisher), "Test");

    // The added publisher changes the other one's text
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(other));
    ASSERT_EQ(
            m_confPublisherManager.publisherTextById(publisher.publisherId), "Test (Test Inc, US)");
    ASSERT_EQ(m_confPublisherManager.publisherTextById(other.publisherId), "TEST (Other, DE)");

    // So does the deleted one
    ASSERT_TRUE(m_confPublisherManager.deleteTrustedPublisher(other.publisherId));
    ASSERT_EQ(m_confPublisherManager.publisherTextById(publisher.publisherId), "Test");
    ASSERT_TRUE(m_confPublisherManager.publisherTextById(other.publisherId).isEmpty());
}

// The command's publisher is given by its name or full signer
TEST_F(ConfPublisherManagerTest, simulatePublisherText)
{
    Publisher publisher = testPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    ASSERT_EQ(m_confPublisherManager.publishersByText("test").size(), 1);
    ASSERT_TRUE(m_confPublisherManager.publishersByText("Unknown").isEmpty());

    Publisher other = testPublisher();
    other.signer = "CN=Test, O=Other, C=DE";
    ASSERT_TRUE(m_confPublisherManager.addPublisher(other));

    ASSERT_EQ(m_confPublisherManager.publishersByText("test").size(), 2);

    const auto publishers = m_confPublisherManager.publishersByText(other.signer);
    ASSERT_EQ(publishers.size(), 1);
    ASSERT_EQ(publishers.constFirst().publisherId, other.publisherId);

    // The ambiguous name is an error listing the signers
    const QVariantList args = { "C:\\test\\app.exe", "1.1.1.1", "publisher=Test" };
    const ProcessCommandArgs p { .args = args };
    ProcessCommandResult r;

    ASSERT_FALSE(ControlCommandSimulate().processCommand(p, r));
    ASSERT_TRUE(r.errorMessage.contains(publisher.signer));
    ASSERT_TRUE(r.errorMessage.contains(other.signer));
}

TEST_F(ConfPublisherManagerTest, publisherById)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    publisher.name = "Test";
    publisher.subject = "CN=Test, O=Test Inc, L=City, C=US";
    publisher.roots = { QString(40, 'A'), QString(40, 'B') };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const Publisher saved = m_confPublisherManager.publisherById(publisher.publisherId);
    ASSERT_EQ(saved.publisherId, publisher.publisherId);
    ASSERT_EQ(saved.signer, publisher.signer);
    ASSERT_EQ(saved.name, publisher.name);
    ASSERT_EQ(saved.subject, publisher.subject);
    ASSERT_EQ(saved.roots, publisher.roots);

    ASSERT_FALSE(m_confPublisherManager.publisherById(0).isValid());
}
