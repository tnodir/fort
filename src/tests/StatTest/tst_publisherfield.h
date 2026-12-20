#pragma once

#include <QCheckBox>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <appinfo/appinfo.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confpublishermanager.h>
#include <form/prog/pages/general/publisherfield.h>
#include <manager/envmanager.h>
#include <util/ioc/ioccontainer.h>

class PublisherFieldTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    Publisher addPublisher();

    static AppInfo signedInfo(const QString &signer);
    static App trustedApp(const Publisher &publisher, bool isWildcard = false);

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    EnvManager m_envManager;
    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfPublisherManager m_confPublisherManager;
};

void PublisherFieldTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<EnvManager>(m_envManager);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);

    m_confManager.setUp();
}

void PublisherFieldTest::TearDown() { }

Publisher PublisherFieldTest::addPublisher()
{
    Publisher publisher = signedInfo("CN=Test").signPublisher();

    m_confPublisherManager.addPublisher(publisher);

    return publisher;
}

AppInfo PublisherFieldTest::signedInfo(const QString &signer)
{
    AppInfo appInfo;
    appInfo.signStatus = AppInfo::SignValid;
    appInfo.signer = signer;
    appInfo.signerRoot = QByteArray(20, 'r');

    return appInfo;
}

App PublisherFieldTest::trustedApp(const Publisher &publisher, bool isWildcard)
{
    App app;
    app.isWildcard = isWildcard;
    app.trustPublisher = true;
    app.setAction(App::ActionAsk);
    app.publisherId = publisher.publisherId;

    return app;
}

TEST_F(PublisherFieldTest, exactPathSignerChanged)
{
    const Publisher publisher = addPublisher();
    ASSERT_TRUE(publisher.isValid());

    PublisherField field;
    field.setAsked(true);

    const auto checkTrusted = [&](bool trusted) {
        ASSERT_EQ(field.isTrustPublisher(), trusted);
        ASSERT_EQ(field.publisher().signer, trusted ? publisher.signer : QString());
    };

    field.initialize(trustedApp(publisher), /*isWildcard=*/false);
    checkTrusted(true);

    // The failed check tells nothing about the signer
    AppInfo errorInfo;
    errorInfo.signStatus = AppInfo::SignError;
    field.setAppInfo(errorInfo);
    checkTrusted(true);

    field.setAppInfo(signedInfo("CN=Test"));
    checkTrusted(true);

    // The trust doesn't return with the file
    field.setAppInfo(signedInfo("CN=Other"));
    checkTrusted(false);
    field.setAppInfo(signedInfo("CN=Test"));
    checkTrusted(false);

    // Another root
    field.initialize(trustedApp(publisher), /*isWildcard=*/false);
    AppInfo rootInfo = signedInfo("CN=Test");
    rootInfo.signerRoot = QByteArray(20, 'o');
    field.setAppInfo(rootInfo);
    checkTrusted(false);

    // Not signed anymore
    field.initialize(trustedApp(publisher), /*isWildcard=*/false);
    AppInfo unsignedInfo;
    unsignedInfo.signStatus = AppInfo::SignUnsigned;
    field.setAppInfo(unsignedInfo);
    checkTrusted(false);
}

// Another file is chosen for a new Program
TEST_F(PublisherFieldTest, newAppFileChanged)
{
    PublisherField field;
    field.setAsked(true);
    field.initialize(App(), /*isWildcard=*/false);

    auto cbTrustPublisher = field.findChild<QCheckBox *>("cbTrustPublisher");
    ASSERT_NE(cbTrustPublisher, nullptr);
    ASSERT_FALSE(cbTrustPublisher->isEnabled());

    field.setAppInfo(signedInfo("CN=Test"));
    ASSERT_TRUE(cbTrustPublisher->isEnabled());

    cbTrustPublisher->setChecked(true);
    ASSERT_TRUE(field.isTrustPublisher());

    // The path is edited, its file isn't checked yet
    field.setAppInfo({});
    ASSERT_FALSE(cbTrustPublisher->isChecked());

    field.setAppInfo(signedInfo("CN=Other"));
    ASSERT_FALSE(field.isTrustPublisher());
    ASSERT_TRUE(field.publisher().signer.isEmpty());
}

// The publisher's root is removed in the Publishers window, while the Program is edited: its save
// doesn't add the root back
TEST_F(PublisherFieldTest, publisherRootRemoved)
{
    const AppInfo fileInfo = signedInfo("CN=Test");
    const QString otherRoot = Publisher::rootText(QByteArray(20, 'o'));

    Publisher publisher = addPublisher();
    publisher.roots.append(otherRoot);
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    PublisherField maskField;
    maskField.initialize(trustedApp(publisher, /*isWildcard=*/true), /*isWildcard=*/true);

    PublisherField field;
    field.setAsked(true);
    field.initialize(trustedApp(publisher), /*isWildcard=*/false);
    field.setAppInfo(fileInfo);

    PublisherField uncheckedField; // its file isn't checked yet
    uncheckedField.setAsked(true);
    uncheckedField.initialize(trustedApp(publisher), /*isWildcard=*/false);

    // Not of another change
    Publisher otherPublisher = signedInfo("CN=Other").signPublisher();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(otherPublisher));
    ASSERT_TRUE(field.isTrustPublisher());

    publisher.roots = { otherRoot };
    ASSERT_TRUE(m_confPublisherManager.updatePublisherRoots(publisher));

    ASSERT_EQ(maskField.publisher().roots, publisher.roots);
    ASSERT_TRUE(maskField.isTrustPublisher());

    ASSERT_FALSE(field.isTrustPublisher());
    ASSERT_TRUE(field.publisher().signer.isEmpty());

    ASSERT_EQ(uncheckedField.publisher().roots, publisher.roots);
    uncheckedField.setAppInfo(fileInfo);
    ASSERT_FALSE(uncheckedField.isTrustPublisher());

    // The deleted publisher is kept: the mask's save adds it again with its last roots
    ASSERT_TRUE(m_confPublisherManager.deletePublisher(publisher.publisherId));
    ASSERT_FALSE(m_confPublisherManager.publisherById(publisher.publisherId).isValid());
    ASSERT_EQ(maskField.publisher().signer, publisher.signer);
    ASSERT_EQ(maskField.publisher().roots, publisher.roots);
}

TEST_F(PublisherFieldTest, wildcardToExactPath)
{
    const Publisher publisher = addPublisher();
    ASSERT_TRUE(publisher.isValid());

    PublisherField field;
    field.setAsked(true);
    field.initialize(trustedApp(publisher, /*isWildcard=*/true), /*isWildcard=*/true);
    ASSERT_TRUE(field.isTrustPublisher());

    // The trust is kept for any action of the mask
    field.setAsked(false);
    ASSERT_TRUE(field.isTrustPublisher());
    ASSERT_EQ(field.publisher().publisherId, publisher.publisherId);
    field.setAsked(true);

    field.setWildcard(false);
    ASSERT_FALSE(field.isTrustPublisher());
    ASSERT_TRUE(field.publisher().signer.isEmpty());

    // The same publisher's file
    field.setAppInfo(signedInfo("CN=Test"));
    ASSERT_FALSE(field.isTrustPublisher());
}
