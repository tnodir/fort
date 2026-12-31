#pragma once

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <googletest.h>
#include <httpserver.h>
#include <inifilesettings.h>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <control/controlworker.h>
#include <rpc/appinfomanagerrpc.h>
#include <rpc/virustotalmanagerrpc.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>
#include <virustotal/virustotalmanager.h>

namespace {

constexpr int vtTimeoutMsecs = 10 * 1000;

// Answers by the file's SHA-256; an unanswered request is left open
class FakeVirusTotal : public HttpServer
{
public:
    static HttpResponse foundResponse(int maliciousCount)
    {
        return { .body = R"({"data": {"attributes": {"last_analysis_stats": {"malicious": )"
                    + QByteArray::number(maliciousCount) + R"(, "undetected": 60}}}})" };
    }

    static HttpResponse notAnalyzedResponse()
    {
        return { .body = R"({"data": {"attributes": {"size": 1}}})" };
    }

    static HttpResponse errorResponse(int status, const QByteArray &code)
    {
        return { .status = status,
            .body = R"({"error": {"code": ")" + code + R"(", "message": "Message"}})" };
    }

    QByteArray requestedHash(int index) const
    {
        const QByteArray line = requests.at(index).header.split('\r').first();
        return QByteArray::fromHex(line.split(' ').value(1).split('/').last());
    }

    bool hasApiKey(int index, const QByteArray &apiKey) const
    {
        return requests.at(index).header.contains("\r\nx-apikey: " + apiKey + "\r\n");
    }

public:
    bool isSilent = false;
    bool isInterrupted = false; // in the middle of the body

    HttpResponse response = foundResponse(0);

protected:
    HttpResponse createResponse(const HttpRequest & /*request*/) override { return response; }

    void writeBody(QTcpSocket *socket, const QByteArray &body) override
    {
        if (isSilent)
            return;

        if (isInterrupted) {
            socket->write(body.left(body.size() / 2));
            socket->disconnectFromHost();
        } else {
            socket->write(body);
        }
    }
};

// The files' hashes are set by the test
class HashAppInfoManager : public AppInfoManager
{
public:
    HashAppInfoManager() : AppInfoManager(":memory:") { }

    bool lookupContentHash(const QString &appPath, QString * /*errorText*/) override
    {
        lookups.append(appPath);
        return true;
    }

    void finishLookup(const QString &appPath, const QByteArray &contentHash)
    {
        emit lookupContentHashFinished(appPath, contentHash);
    }

public:
    QStringList lookups;
};

class TestVirusTotalManager : public VirusTotalManager
{
public:
    explicit TestVirusTotalManager(quint16 port, const QString &filePath = ":memory:") :
        VirusTotalManager(filePath),
        m_filesUrl(QString("http://127.0.0.1:%1/api/v3/files/").arg(port))
    {
    }

    qint64 currentMsecs() const override { return VirusTotalManager::currentMsecs() + clockOffset; }

public:
    qint64 clockOffset = 0;

protected:
    QString filesUrl() const override { return m_filesUrl; }

private:
    QString m_filesUrl;
};

QByteArray vtHash(char c)
{
    return QByteArray(32, c);
}

}

class VirusTotalManagerTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void setMode(IniOptions::VirusTotalMode mode);
    void setApiKey(const QString &apiKey);

    // The file's path is its hash's character
    void checkFile(char c, bool refresh = false);
    void checkFiles(const char *chars);

    bool waitFinished(int count);
    bool waitRequests(int count);

    QString finishedPath(int index) const { return m_finished.at(index).at(0).toString(); }
    VirusTotalReport finishedReport(int index) const
    {
        return m_finished.at(index).at(1).value<VirusTotalReport>();
    }

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    HashAppInfoManager m_appInfoManager;

    FakeVirusTotal m_server;
    TestVirusTotalManager m_manager { m_server.port() };

    QSignalSpy m_finished { &m_manager, &VirusTotalManager::checkFinished };
};

void VirusTotalManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);

    m_settings.iniOpt().setVirusTotalMode(IniOptions::VirusTotalByButton);
    m_settings.iniOpt().setVirusTotalApiKey("Key1");
    m_settings.iniOpt().saveAndClear();

    m_manager.setUp();
}

void VirusTotalManagerTest::TearDown()
{
    m_manager.tearDown();
}

void VirusTotalManagerTest::setMode(IniOptions::VirusTotalMode mode)
{
    m_settings.iniOpt().setVirusTotalMode(mode);
    m_settings.iniOpt().saveAndClear();

    emit m_confManager.iniChanged();
}

void VirusTotalManagerTest::setApiKey(const QString &apiKey)
{
    m_settings.iniOpt().setVirusTotalApiKey(apiKey);
    m_settings.iniOpt().saveAndClear();

    emit m_confManager.iniChanged();
}

void VirusTotalManagerTest::checkFile(char c, bool refresh)
{
    const QString appPath { QLatin1Char(c) };

    m_manager.checkFile(appPath, refresh);
    m_appInfoManager.finishLookup(appPath, vtHash(c));
}

void VirusTotalManagerTest::checkFiles(const char *chars)
{
    for (; *chars != '\0'; ++chars) {
        checkFile(*chars);
    }
}

bool VirusTotalManagerTest::waitFinished(int count)
{
    return QTest::qWaitFor([&] { return m_finished.size() >= count; }, vtTimeoutMsecs);
}

bool VirusTotalManagerTest::waitRequests(int count)
{
    return QTest::qWaitFor([&] { return m_server.requests.size() >= count; }, vtTimeoutMsecs);
}

TEST_F(VirusTotalManagerTest, foundReport)
{
    m_server.response = FakeVirusTotal::foundResponse(3);

    const qint64 startTime = m_manager.currentMsecs() / 1000;

    checkFile('a');
    ASSERT_TRUE(waitFinished(1));

    ASSERT_EQ(finishedPath(0), "a");

    const VirusTotalReport report = finishedReport(0);
    ASSERT_EQ(report.status, VirusTotalReport::StatusFound);
    ASSERT_EQ(report.maliciousCount, 3);
    ASSERT_EQ(report.totalCount, 63);
    ASSERT_GE(report.checkTime, startTime);

    // Only the hash is sent. The header is in lower case
    ASSERT_EQ(m_server.requests.size(), 1);
    ASSERT_TRUE(m_server.requests.at(0).header.startsWith(
            "get /api/v3/files/" + vtHash('a').toHex() + " http/1.1\r\n"));
    ASSERT_TRUE(m_server.requests.at(0).body.isEmpty());
    ASSERT_TRUE(m_server.hasApiKey(0, "key1"));

    // Cached
    checkFile('a');
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(finishedReport(1).maliciousCount, 3);
    ASSERT_EQ(finishedReport(1).checkTime, report.checkTime);
    ASSERT_EQ(m_server.requests.size(), 1);
}

// The answer is kept in each file's info, the cached one too
TEST_F(VirusTotalManagerTest, savedReport)
{
    const auto checkContentOf = [&](const QString &filePath) {
        AppInfo appInfo;
        m_appInfoManager.loadContentHash(filePath, appInfo);
        m_manager.checkFile(filePath);
        m_appInfoManager.finishLookup(filePath, appInfo.contentHash);
    };

    const auto savedReport = [&](const QString &filePath) {
        AppInfo appInfo;
        m_appInfoManager.loadInfoFromDb(filePath, appInfo);
        return appInfo.virusTotalReport;
    };

    const QString filePath = m_tempDir.filePath("app.exe");
    const QString copyPath = m_tempDir.filePath("copy.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "test"));
    ASSERT_TRUE(FileUtil::writeFile(copyPath, "test"));

    m_server.response = FakeVirusTotal::foundResponse(3);

    checkContentOf(filePath);
    ASSERT_TRUE(waitFinished(1));
    ASSERT_EQ(savedReport(filePath).resultText(), "3/63");
    ASSERT_EQ(savedReport(filePath).checkTime, finishedReport(0).checkTime);
    ASSERT_EQ(savedReport(copyPath).status, VirusTotalReport::StatusNone);

    checkContentOf(copyPath);
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(m_server.requests.size(), 1);
    ASSERT_EQ(savedReport(copyPath).resultText(), "3/63");
}

TEST_F(VirusTotalManagerTest, fileError)
{
    m_manager.checkFile("a");
    m_appInfoManager.finishLookup("a", {});

    ASSERT_EQ(m_finished.size(), 1);
    ASSERT_EQ(finishedPath(0), "a");
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusFileError);
}

TEST_F(VirusTotalManagerTest, sameFiles)
{
    // Looked up by the others
    m_appInfoManager.finishLookup("z", vtHash('z'));

    // The file is hashed once
    m_manager.checkFile("a");
    m_manager.checkFile("a");
    ASSERT_EQ(m_appInfoManager.lookups, QStringList({ "a" }));

    // The copies are requested once
    m_manager.checkFile("copy");
    m_appInfoManager.finishLookup("a", vtHash('a'));
    m_appInfoManager.finishLookup("copy", vtHash('a'));

    // The requested file is checked again
    checkFile('a');

    ASSERT_TRUE(waitFinished(2));
    ASSERT_EQ(finishedPath(0), "a");
    ASSERT_EQ(finishedPath(1), "copy");

    // The next request comes after the other ones
    checkFile('b');
    ASSERT_TRUE(waitFinished(3));
    ASSERT_EQ(finishedPath(2), "b");

    ASSERT_EQ(m_server.requests.size(), 2);
    ASSERT_EQ(m_server.requestedHash(0), vtHash('a'));
    ASSERT_EQ(m_server.requestedHash(1), vtHash('b'));
}

// The next request is sent after the previous one's reply
TEST_F(VirusTotalManagerTest, singleRequest)
{
    m_server.isSilent = true;

    checkFiles("abc");
    ASSERT_TRUE(waitRequests(1));

    m_server.isSilent = false;
    setApiKey("Key2");

    ASSERT_TRUE(waitFinished(3));
    ASSERT_EQ(finishedPath(0), "a");
    ASSERT_EQ(finishedPath(1), "c");
    ASSERT_EQ(finishedPath(2), "b");

    // The unanswered request is repeated by the new key
    ASSERT_EQ(m_server.requests.size(), 4);
    ASSERT_EQ(m_server.requestedHash(0), vtHash('a'));
    ASSERT_TRUE(m_server.hasApiKey(0, "key1"));
    ASSERT_EQ(m_server.requestedHash(1), vtHash('a'));
    ASSERT_TRUE(m_server.hasApiKey(1, "key2"));
    ASSERT_EQ(m_server.requestedHash(3), vtHash('b'));
}

// The last asked file is requested first, but after the current request
TEST_F(VirusTotalManagerTest, requestsOrder)
{
    m_server.isSilent = true;

    checkFiles("abc");
    ASSERT_TRUE(waitRequests(1));

    // The queued and the requested ones are asked for again
    checkFiles("bda");

    m_server.isSilent = false;
    setApiKey("Key2");

    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(finishedPath(0), "a");
    ASSERT_EQ(finishedPath(1), "d");
    ASSERT_EQ(finishedPath(2), "b");
    ASSERT_EQ(finishedPath(3), "c");
    ASSERT_EQ(m_server.requests.size(), 5);
}

TEST_F(VirusTotalManagerTest, minuteLimit)
{
    checkFiles("abcde");
    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(m_server.requests.size(), 4);

    ASSERT_EQ(finishedPath(0), "a");
    ASSERT_EQ(finishedPath(1), "e");
    ASSERT_EQ(finishedPath(2), "d");
    ASSERT_EQ(finishedPath(3), "c");

    // Its timer is started again by the next check, for the rest of the minute.
    // Nothing is requested meanwhile: the last asked file is the first one
    m_manager.clockOffset = 59 * 1000;
    checkFiles("fgb");
    ASSERT_EQ(m_server.requests.size(), 4);

    ASSERT_TRUE(waitFinished(7));
    ASSERT_EQ(finishedPath(4), "b");
    ASSERT_EQ(finishedPath(5), "g");
    ASSERT_EQ(finishedPath(6), "f");
    ASSERT_EQ(finishedReport(6).status, VirusTotalReport::StatusFound);
    ASSERT_EQ(m_server.requests.size(), 7);
}

// A new key has its own limits
TEST_F(VirusTotalManagerTest, newKeyLimit)
{
    checkFiles("abcde");
    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(m_server.requests.size(), 4);

    setApiKey("Key2");

    ASSERT_TRUE(waitFinished(5));
    ASSERT_EQ(m_server.requests.size(), 5);
    ASSERT_TRUE(m_server.hasApiKey(4, "key2"));
}

TEST_F(VirusTotalManagerTest, limitExceeded)
{
    m_server.response = FakeVirusTotal::errorResponse(429, "QuotaExceededError");

    checkFile('a');
    ASSERT_TRUE(waitFinished(1));
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusLimitExceeded);
    ASSERT_EQ(finishedReport(0).errorText, "Message");
    ASSERT_NEAR(finishedReport(0).retryTime, finishedReport(0).checkTime + 60, 1);

    // The first pause is of a minute, the next one is longer
    m_manager.clockOffset = 60 * 1000;
    checkFile('b');
    ASSERT_TRUE(waitFinished(2));
    ASSERT_EQ(m_server.requests.size(), 2);
    ASSERT_NEAR(finishedReport(1).retryTime, finishedReport(1).checkTime + 120, 1);

    // Not waited for
    checkFiles("cd");
    ASSERT_EQ(m_finished.size(), 4);
    ASSERT_EQ(finishedPath(2), "c");
    ASSERT_EQ(finishedReport(2).status, VirusTotalReport::StatusLimitExceeded);
    ASSERT_EQ(finishedReport(3).status, VirusTotalReport::StatusLimitExceeded);
    ASSERT_EQ(finishedReport(2).retryTime, finishedReport(1).retryTime);
    ASSERT_EQ(finishedReport(3).retryTime, finishedReport(1).retryTime);

    // After the pause
    m_server.response = FakeVirusTotal::errorResponse(404, "NotFoundError");
    m_manager.clockOffset = 4 * 60 * 1000;

    checkFile('c');
    ASSERT_TRUE(waitFinished(5));
    ASSERT_EQ(finishedReport(4).status, VirusTotalReport::StatusNotFound);
    ASSERT_EQ(finishedReport(4).retryTime, 0);
    ASSERT_EQ(m_server.requests.size(), 3);
}

TEST_F(VirusTotalManagerTest, keyRejected)
{
    m_server.response = FakeVirusTotal::errorResponse(401, "WrongCredentialsError");

    checkFiles("abc");
    ASSERT_TRUE(waitFinished(3));

    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(finishedReport(i).status, VirusTotalReport::StatusKeyRejected);
    }
    ASSERT_EQ(m_server.requests.size(), 1);

    // Not cached
    m_server.response = FakeVirusTotal::foundResponse(1);
    setApiKey("Key2");

    checkFile('a');
    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(finishedReport(3).status, VirusTotalReport::StatusFound);
}

// Each request could wait for its timeout
TEST_F(VirusTotalManagerTest, noAnswer)
{
    m_server.isAborting = true;

    checkFiles("abc");
    ASSERT_TRUE(waitFinished(3));

    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(finishedReport(i).status, VirusTotalReport::StatusNoAnswer);
        ASSERT_FALSE(finishedReport(i).errorText.isEmpty());
    }

    // The connection may be tried again
    for (int i = 0; i < m_server.requests.size(); ++i) {
        ASSERT_EQ(m_server.requestedHash(i), vtHash('a'));
    }

    // Neither cached nor paused
    m_server.isAborting = false;

    checkFile('a');
    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(finishedReport(3).status, VirusTotalReport::StatusFound);
}

TEST_F(VirusTotalManagerTest, interruptedReply)
{
    m_server.isInterrupted = true;

    checkFile('a');
    ASSERT_TRUE(waitFinished(1));
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusError);
    ASSERT_FALSE(finishedReport(0).errorText.isEmpty());
    ASSERT_NE(finishedReport(0).errorText, "HTTP 200");

    // The code tells more than the connection's error
    m_server.response = FakeVirusTotal::errorResponse(503, "TransientError");

    checkFile('a');
    ASSERT_TRUE(waitFinished(2));
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusError);
    ASSERT_EQ(finishedReport(1).errorText, "HTTP 503");

    // A complete reply, but not about the file
    m_server.isInterrupted = false;
    m_server.response = { .body = "{}" };

    checkFile('a');
    ASSERT_TRUE(waitFinished(3));
    ASSERT_EQ(finishedReport(2).errorText, "HTTP 200");
}

// The cache's file is created by the first check
TEST_F(VirusTotalManagerTest, cacheFile)
{
    const QString filePath = m_tempDir.filePath("virustotal.db");

    TestVirusTotalManager manager(m_server.port(), filePath);
    QSignalSpy finished(&manager, &VirusTotalManager::checkFinished);

    manager.setUp();
    ASSERT_FALSE(QFile::exists(filePath));

    for (int i = 1; i <= 2; ++i) {
        manager.checkFile("a");
        m_appInfoManager.finishLookup("a", vtHash('a'));
        ASSERT_TRUE(QFile::exists(filePath));

        ASSERT_TRUE(QTest::qWaitFor([&] { return finished.size() == i; }, vtTimeoutMsecs));
    }
    ASSERT_EQ(m_server.requests.size(), 1);

    manager.tearDown();
}

// The files are checked without the cache, its opening isn't repeated
TEST_F(VirusTotalManagerTest, failedCacheFile)
{
    const QString filePath = m_tempDir.filePath("cache/virustotal.db");

    TestVirusTotalManager manager(m_server.port(), filePath);
    QSignalSpy finished(&manager, &VirusTotalManager::checkFinished);

    manager.setUp();

    for (int i = 1; i <= 2; ++i) {
        manager.checkFile("a");
        m_appInfoManager.finishLookup("a", vtHash('a'));

        ASSERT_TRUE(QTest::qWaitFor([&] { return finished.size() == i; }, vtTimeoutMsecs));
        ASSERT_EQ(finished.last().at(1).value<VirusTotalReport>().status,
                VirusTotalReport::StatusFound);
        ASSERT_EQ(m_server.requests.size(), i);

        ASSERT_TRUE(QDir(m_tempDir.path()).mkpath("cache"));
        ASSERT_FALSE(QFile::exists(filePath));
    }

    manager.tearDown();
}

TEST_F(VirusTotalManagerTest, removedKey)
{
    m_server.isSilent = true;

    checkFiles("ab");
    ASSERT_TRUE(waitRequests(1));

    setApiKey({});

    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(finishedReport(0).status, VirusTotalReport::StatusNone);
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusNone);

    checkFile('c');
    ASSERT_EQ(m_finished.size(), 3);
    ASSERT_EQ(finishedReport(2).status, VirusTotalReport::StatusNone);
}

TEST_F(VirusTotalManagerTest, modeOff)
{
    m_server.isSilent = true;

    checkFiles("abc");
    m_manager.checkFile("d"); // being hashed
    ASSERT_TRUE(waitRequests(1));

    setMode(IniOptions::VirusTotalOff);
    ASSERT_EQ(m_finished.size(), 3);

    m_appInfoManager.finishLookup("d", vtHash('d'));
    ASSERT_EQ(m_finished.size(), 4);

    checkFile('e');
    ASSERT_EQ(m_finished.size(), 5);

    for (int i = 0; i < 5; ++i) {
        ASSERT_EQ(finishedReport(i).status, VirusTotalReport::StatusNone);
    }

    // The interrupted request isn't sent again
    QTest::qWait(100);
    ASSERT_EQ(m_server.requests.size(), 1);
    ASSERT_EQ(m_finished.size(), 5);

    m_server.isSilent = false;
    setMode(IniOptions::VirusTotalAutoAlert);

    checkFile('a');
    ASSERT_TRUE(waitFinished(6));
    ASSERT_EQ(finishedReport(5).status, VirusTotalReport::StatusFound);
    ASSERT_EQ(m_server.requests.size(), 2);
}

// Only a cached report without a verdict is requested again
TEST_F(VirusTotalManagerTest, refresh)
{
    m_server.response = FakeVirusTotal::errorResponse(404, "NotFoundError");
    checkFile('a');
    ASSERT_TRUE(waitFinished(1));

    checkFile('a');
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusNotFound);

    m_server.response = FakeVirusTotal::notAnalyzedResponse();
    checkFile('a', /*refresh=*/true);
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_TRUE(waitFinished(3));
    ASSERT_EQ(finishedReport(2).status, VirusTotalReport::StatusFound);
    ASSERT_FALSE(finishedReport(2).isAnalyzed());

    m_server.response = FakeVirusTotal::foundResponse(1);
    checkFile('a', /*refresh=*/true);
    ASSERT_EQ(m_finished.size(), 3);
    ASSERT_TRUE(waitFinished(4));
    ASSERT_EQ(finishedReport(3).maliciousCount, 1);

    checkFile('a', /*refresh=*/true);
    ASSERT_EQ(m_finished.size(), 5);
    ASSERT_EQ(finishedReport(4).maliciousCount, 1);
    ASSERT_EQ(m_server.requests.size(), 3);
}

TEST_F(VirusTotalManagerTest, mergedRefresh)
{
    m_server.response = FakeVirusTotal::errorResponse(404, "NotFoundError");
    checkFile('a');
    ASSERT_TRUE(waitFinished(1));

    // While the file is hashed
    m_server.response = FakeVirusTotal::foundResponse(1);
    m_manager.checkFile("a");
    m_manager.checkFile("a", /*refresh=*/true);
    m_manager.checkFile("a");
    ASSERT_EQ(m_appInfoManager.lookups.size(), 2);

    m_appInfoManager.finishLookup("a", vtHash('a'));
    ASSERT_EQ(m_finished.size(), 1);

    // While it's requested: the former report isn't the answer
    checkFile('a');
    ASSERT_EQ(m_finished.size(), 1);

    ASSERT_TRUE(waitFinished(2));
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusFound);
    ASSERT_EQ(m_server.requests.size(), 2);

    // The next check isn't a refresh
    checkFile('a');
    ASSERT_EQ(m_finished.size(), 3);
}

TEST_F(VirusTotalManagerTest, refreshWithoutKey)
{
    m_server.response = FakeVirusTotal::errorResponse(404, "NotFoundError");
    checkFile('a');
    ASSERT_TRUE(waitFinished(1));

    setApiKey({});

    checkFile('a', /*refresh=*/true);
    ASSERT_EQ(m_finished.size(), 2);
    ASSERT_EQ(finishedReport(1).status, VirusTotalReport::StatusNotFound);
    ASSERT_EQ(m_server.requests.size(), 1);
}

TEST_F(VirusTotalManagerTest, reportArgs)
{
    VirusTotalReport report;
    report.status = VirusTotalReport::StatusError;
    report.maliciousCount = 1;
    report.suspiciousCount = 2;
    report.totalCount = 65535;
    report.analysisTime = 1735000000;
    report.checkTime = 5000000000;
    report.retryTime = 5000000060;
    report.errorText = "Error";

    const QVariantList args = VirusTotalManagerRpc::reportToVarList(report);

    ASSERT_FALSE(ControlWorker::buildCommandData(
            Control::Rpc_VirusTotalManager_checkFinished, 1, { "a", QVariant(args) })
                    .isEmpty());

    const VirusTotalReport argsReport = VirusTotalManagerRpc::varListToReport(args);
    ASSERT_EQ(argsReport.status, report.status);
    ASSERT_EQ(argsReport.maliciousCount, report.maliciousCount);
    ASSERT_EQ(argsReport.suspiciousCount, report.suspiciousCount);
    ASSERT_EQ(argsReport.totalCount, report.totalCount);
    ASSERT_EQ(argsReport.analysisTime, report.analysisTime);
    ASSERT_EQ(argsReport.checkTime, report.checkTime);
    ASSERT_EQ(argsReport.retryTime, report.retryTime);
    ASSERT_EQ(argsReport.errorText, report.errorText);
}

TEST_F(VirusTotalManagerTest, clientRefresh)
{
    m_ioc.set<VirusTotalManager>(m_manager);

    m_server.response = FakeVirusTotal::errorResponse(404, "NotFoundError");
    checkFile('a');
    ASSERT_TRUE(waitFinished(1));

    for (const bool refresh : { false, true }) {
        ProcessCommandResult r;
        const QVariantList args = { "a", refresh };
        ASSERT_TRUE(VirusTotalManagerRpc::processServerCommand(
                { .command = Control::Rpc_VirusTotalManager_checkFile, .args = args }, r));
        ASSERT_TRUE(r.ok);

        m_appInfoManager.finishLookup("a", vtHash('a'));
        ASSERT_EQ(m_finished.size(), 2);
    }

    ASSERT_TRUE(waitFinished(3));
    ASSERT_EQ(m_server.requests.size(), 2);
}

// A client can't pass a file's hash or report to the service
TEST_F(VirusTotalManagerTest, clientAnswers)
{
    m_ioc.set<VirusTotalManager>(m_manager);

    m_manager.checkFile("a");

    ProcessCommandResult r;

    const QVariantList hashArgs = { "a", vtHash('b') };
    ASSERT_FALSE(AppInfoManagerRpc::processServerCommand(
            { .command = Control::Rpc_AppInfoManager_lookupContentHashFinished, .args = hashArgs },
            r));

    const QVariantList reportArgs = { "a",
        QVariant(VirusTotalManagerRpc::reportToVarList(VirusTotalReport())) };
    ASSERT_FALSE(VirusTotalManagerRpc::processServerCommand(
            { .command = Control::Rpc_VirusTotalManager_checkFinished, .args = reportArgs }, r));

    ASSERT_TRUE(m_finished.isEmpty());

    m_appInfoManager.finishLookup("a", vtHash('a'));

    ASSERT_TRUE(waitFinished(1));
    ASSERT_EQ(m_server.requestedHash(0), vtHash('a'));
}
