#pragma once

#include <QEventLoop>
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <ares.h>

#include <googletest.h>

#include <dns/dnsanswer.h>
#include <dns/dnshttpsresolver.h>
#include <dns/dnsprovider.h>
#include <dns/dnsquery.h>
#include <dns/dnsserverstest.h>
#include <dns/dnsutil.h>
#include <util/net/netformatutil.h>

#if !defined(FORT_WIN7_COMPAT)
#    include <dns/dnshttp3resolver.h>
#endif

#include "dnstestutil.h"

class DnsUpstreamTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void DnsUpstreamTest::SetUp() { }

void DnsUpstreamTest::TearDown() { }

namespace {

struct HttpRequest
{
    QByteArray header; // in lower case
    QByteArray body;
};

// An HTTP/1.1 server answering the DNS queries with an address
class HttpServer
{
public:
    explicit HttpServer(int status = 200) : status(status)
    {
        m_server.listen(QHostAddress::LocalHost);

        QObject::connect(
                &m_server, &QTcpServer::newConnection, &m_server, [&] { acceptConnections(); });
    }

    DnsHttpsServer dnsServer() const
    {
        return DnsHttpsServer(
                QUrl(QString("http://127.0.0.1:%1/dns-query").arg(m_server.serverPort())));
    }

public:
    bool trickling = false; // writes the response's body by a byte a second
    int status = 0;
    QList<HttpRequest> requests;

private:
    void acceptConnections()
    {
        while (QTcpSocket *socket = m_server.nextPendingConnection()) {
            QObject::connect(
                    socket, &QTcpSocket::readyRead, socket, [=, this] { readRequest(socket); });
        }
    }

    void readRequest(QTcpSocket *socket)
    {
        const QByteArray data = socket->peek(socket->bytesAvailable());

        const qsizetype headerSize = data.indexOf("\r\n\r\n") + 4;
        if (headerSize < 4)
            return;

        const QByteArray header = data.left(headerSize).toLower();
        const QByteArray lengthKey = "content-length:";
        const qsizetype lengthPos = header.indexOf(lengthKey);
        const qsizetype bodySize =
                (lengthPos < 0) ? 0 : atoi(header.constData() + lengthPos + lengthKey.size());

        if (data.size() < headerSize + bodySize)
            return;

        socket->readAll();

        const HttpRequest request = { header, data.mid(headerSize, bodySize) };
        requests.append(request);

        writeResponse(socket, (status == 200) ? createAnswer(request.body) : QByteArray());
    }

    void writeResponse(QTcpSocket *socket, const QByteArray &body)
    {
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " Status\r\n"
                + "Content-Type: application/dns-message\r\n"
                + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n");

        if (trickling) {
            writeTrickle(socket, body);
        } else {
            socket->write(body);
        }
    }

    static void writeTrickle(QTcpSocket *socket, const QByteArray &body)
    {
        auto timer = new QTimer(socket);
        timer->start(1000);

        QObject::connect(timer, &QTimer::timeout, socket,
                [=, pos = qsizetype(0)]() mutable { socket->write(body.mid(pos++, 1)); });
    }

    static QByteArray createAnswer(const QByteArray &queryData)
    {
        DnsQuery query;
        if (!query.parse(queryData))
            return {};

        const QByteArray name = query.name().toLatin1();

        const DnsRecordPtr record = createRecord(
                query.id(), ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA, name.constData());
        addAddressRr(record.get(), name.constData(), "1.2.3.4", 60);

        return DnsUtil::writeRecord(record.get());
    }

private:
    QTcpServer m_server;
};

}

TEST_F(DnsUpstreamTest, httpsServers)
{
    DnsHttpsServer server;

    // By the address
    ASSERT_TRUE(server.parse("https://1.1.1.1/dns-query"));
    ASSERT_EQ(server.url(), QUrl("https://1.1.1.1/dns-query"));
    ASSERT_TRUE(server.verifyName().isEmpty());

    // By the name with the address
    ASSERT_TRUE(server.parse("https://dns.example/dns-query?ip=192.0.2.1"));
    ASSERT_EQ(server.url(), QUrl("https://192.0.2.1/dns-query"));
    ASSERT_EQ(server.verifyName(), "dns.example");

    ASSERT_TRUE(server.parse(" HTTPS://Dns.Example:8443/query?a=1&ip=2001:db8::1 "));
    ASSERT_EQ(server.url(), QUrl("https://[2001:db8::1]:8443/query?a=1"));
    ASSERT_EQ(server.verifyName(), "dns.example");

#if !defined(FORT_WIN7_COMPAT)
    // By HTTP/3
    ASSERT_TRUE(server.parse("h3://dns.example/dns-query?ip=192.0.2.1"));
    ASSERT_EQ(server.url(), QUrl("h3://192.0.2.1/dns-query"));
    ASSERT_EQ(server.verifyName(), "dns.example");
#endif

    // Without the address
    ASSERT_FALSE(server.parse("https://dns.example/dns-query"));
    ASSERT_FALSE(server.parse("https://dns.example/dns-query?ip=dns2.example"));
    // Two addresses
    ASSERT_FALSE(server.parse("https://1.1.1.1/dns-query?ip=1.0.0.1"));
    // Not HTTPS
    ASSERT_FALSE(server.parse("http://1.1.1.1/dns-query"));
    ASSERT_FALSE(server.parse("1.1.1.1"));

    // The servers
    ASSERT_EQ(DnsUtil::splitServers(" https://1.1.1.1/dns-query,\n9.9.9.9 ,\r\n\n1.0.0.1 1.1.1.1"),
            QStringList({ "https://1.1.1.1/dns-query", "9.9.9.9", "1.0.0.1", "1.1.1.1" }));
    ASSERT_TRUE(DnsUtil::splitServers(" ,\n").isEmpty());

    ASSERT_EQ(DnsHttpsServer::serverProtocol("HTTPS://1.1.1.1/dns-query"),
            DnsHttpsServer::ProtocolHttps);
#if !defined(FORT_WIN7_COMPAT)
    ASSERT_EQ(DnsHttpsServer::serverProtocol("H3://1.1.1.1/dns-query"),
            DnsHttpsServer::ProtocolHttp3);
#endif
    ASSERT_EQ(DnsHttpsServer::serverProtocol("1.1.1.1"), DnsHttpsServer::ProtocolPlain);
    ASSERT_EQ(DnsHttpsServer::serverProtocol({}), DnsHttpsServer::ProtocolPlain);

    // The mixed protocols in any order
    ASSERT_TRUE(DnsHttpsServer::isMixedServers({ "https://1.1.1.1/dns-query", "9.9.9.9" }));
    ASSERT_TRUE(DnsHttpsServer::isMixedServers({ "9.9.9.9", "https://1.1.1.1/dns-query" }));
    ASSERT_TRUE(DnsHttpsServer::isMixedServers(
            { "https://1.1.1.1/dns-query", "h3://1.1.1.1/dns-query" }));
    ASSERT_FALSE(DnsHttpsServer::isMixedServers({ "1.1.1.1", "9.9.9.9" }));
    ASSERT_FALSE(DnsHttpsServer::isMixedServers(
            { "https://1.1.1.1/dns-query", "https://9.9.9.9/dns-query" }));
    ASSERT_FALSE(DnsHttpsServer::isMixedServers({}));

    ASSERT_EQ(DnsResolver::create({ "9.9.9.9", "https://1.1.1.1/dns-query" }), nullptr);

#if !defined(FORT_WIN7_COMPAT)
    {
        const auto resolver = DnsResolver::create({ "h3://1.1.1.1/dns-query" });
        ASSERT_NE(qobject_cast<DnsHttp3Resolver *>(resolver.get()), nullptr);
    }
#endif

    const auto servers = DnsHttpsServer::parseServers(
            { "https://1.1.1.1/dns-query", "https://dns.example/dns-query?ip=192.0.2.1" });
    ASSERT_EQ(servers.size(), 2);
    ASSERT_EQ(servers.at(0).url(), QUrl("https://1.1.1.1/dns-query"));
    ASSERT_EQ(servers.at(1).verifyName(), "dns.example");

    ASSERT_TRUE(DnsHttpsServer::parseServers({ "https://1.1.1.1/dns-query", "9.9.9.9" }).isEmpty());

    // The HTTP/3 servers' addresses
#if !defined(FORT_WIN7_COMPAT)
    ASSERT_EQ(DnsHttpsServer::http3Addresses({ "h3://1.1.1.1/dns-query",
                      "h3://dns.example/dns-query?ip=2001:db8::1", "h3://dns.example/dns-query",
                      "https://9.9.9.9/dns-query", "8.8.8.8" }),
            QStringList({ "1.1.1.1", "2001:db8::1" }));
#endif
    ASSERT_TRUE(DnsHttpsServer::http3Addresses({ "https://1.1.1.1/dns-query" }).isEmpty());
}

TEST_F(DnsUpstreamTest, httpsResolver)
{
    HttpServer failedServer(500);
    HttpServer server;

    DnsHttpsResolver resolver;
    resolver.setServers({ failedServer.dnsServer(), server.dnsServer() });

    DnsRequest request;
    ASSERT_TRUE(request.query.parse(writeQuery(0x2222, "www.example.com", /*withOpt=*/false)));

    QEventLoop loop;
    DnsAnswer resolvedAnswer;
    QObject::connect(&resolver, &DnsHttpsResolver::resolved, &loop,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                resolvedAnswer = answer;
                loop.quit();
            });

    resolver.resolve(request);
    loop.exec();

    // The next server is asked after the failed one
    ASSERT_EQ(failedServer.requests.size(), 1);
    ASSERT_EQ(server.requests.size(), 1);

    // The query is posted without the id
    {
        const HttpRequest &httpRequest = server.requests.constFirst();
        ASSERT_TRUE(httpRequest.header.startsWith("post /dns-query http/1.1\r\n"));
        ASSERT_TRUE(httpRequest.header.contains("content-type: application/dns-message\r\n"));
        ASSERT_TRUE(httpRequest.header.contains("accept: application/dns-message\r\n"));

        DnsQuery query;
        ASSERT_TRUE(query.parse(httpRequest.body));
        ASSERT_EQ(query.id(), 0);
        ASSERT_EQ(query.name(), "www.example.com");
    }

    // The client's id in the answer
    {
        const DnsRecordPtr record = DnsUtil::parseRecord(resolvedAnswer.response());
        ASSERT_NE(record, nullptr);
        ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x2222);

        ASSERT_EQ(resolvedAnswer.addresses().ip4Array(),
                QVector<quint32>({ NetFormatUtil::textToIp4("1.2.3.4") }));
        ASSERT_TRUE(resolvedAnswer.error().isEmpty());
    }

    // The failed server is asked after the other ones
    resolver.resolve(request);
    loop.exec();

    ASSERT_EQ(failedServer.requests.size(), 1);
    ASSERT_EQ(server.requests.size(), 2);

    // All servers failed
    server.status = 500;

    resolver.resolve(request);
    loop.exec();

    ASSERT_EQ(server.requests.size(), 3);
    ASSERT_EQ(failedServer.requests.size(), 2);

    const DnsRecordPtr record = DnsUtil::parseRecord(resolvedAnswer.response());
    ASSERT_NE(record, nullptr);
    ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x2222);
    ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_SERVFAIL);
    ASSERT_EQ(resolvedAnswer.rcode(), ARES_RCODE_SERVFAIL);

    // The last server's error
    ASSERT_FALSE(resolvedAnswer.error().isEmpty());
}

TEST_F(DnsUpstreamTest, httpsResolverTimeout)
{
    HttpServer slowServer;
    slowServer.trickling = true;
    HttpServer server;

    DnsHttpsResolver resolver;
    resolver.setServers({ slowServer.dnsServer(), server.dnsServer() });

    DnsRequest request;
    ASSERT_TRUE(request.query.parse(writeQuery(0x3333, "www.example.com", /*withOpt=*/false)));

    QEventLoop loop;
    DnsAnswer resolvedAnswer;
    QObject::connect(&resolver, &DnsHttpsResolver::resolved, &loop,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                resolvedAnswer = answer;
                loop.quit();
            });

    // Not to hang on the failure: the slow server's body takes longer
    QTimer::singleShot(3 * DnsHttpsBaseResolver::requestTimeout, &loop, &QEventLoop::quit);

    resolver.resolve(request);
    loop.exec();

    // The next server is asked after the slow one's timeout
    ASSERT_EQ(slowServer.requests.size(), 1);
    ASSERT_EQ(server.requests.size(), 1);

    ASSERT_EQ(resolvedAnswer.addresses().ip4Array(),
            QVector<quint32>({ NetFormatUtil::textToIp4("1.2.3.4") }));
}

namespace {

// Asks no server, as a client's test whose service doesn't send the results
class DnsServersTestNoResults : public DnsServersTest
{
public:
    using DnsServersTest::DnsServersTest;

    void start() override { startTimeout(); }
};

}

TEST_F(DnsUpstreamTest, serversTestNoResults)
{
    DnsServersTestNoResults test({ "1.1.1.1", "8.8.8.8" });
    test.setTimeout(100);

    int finishedCount = 0;
    QEventLoop loop;
    QObject::connect(&test, &DnsServersTest::finished, &loop, [&] {
        ++finishedCount;
        loop.quit();
    });

    test.start();
    ASSERT_FALSE(test.isFinished());

    loop.exec();

    ASSERT_EQ(test.results().at(0).status, DnsServerResult::StatusTimeout);
    ASSERT_EQ(test.results().at(1).status, DnsServerResult::StatusTimeout);

    // The late result keeps the Timeout
    test.setResult(0, { .status = DnsServerResult::StatusAnswered });
    ASSERT_EQ(test.results().at(0).status, DnsServerResult::StatusTimeout);
    ASSERT_EQ(finishedCount, 1);
}

TEST_F(DnsUpstreamTest, serversTest)
{
    // The upstream server answering NXDOMAIN
    QUdpSocket server;
    ASSERT_TRUE(server.bind(QHostAddress::LocalHost, 0));

    QObject::connect(&server, &QUdpSocket::readyRead, &server, [&] {
        while (server.hasPendingDatagrams()) {
            const QNetworkDatagram datagram = server.receiveDatagram();

            DnsQuery query;
            if (!query.parse(datagram.data()))
                continue;

            DnsAnswer answer;
            answer.setRcode(query, ARES_RCODE_NXDOMAIN);
            server.writeDatagram(
                    answer.response(), datagram.senderAddress(), datagram.senderPort());
        }
    });

    // The upstream server not answering
    QUdpSocket silentServer;
    ASSERT_TRUE(silentServer.bind(QHostAddress::LocalHost, 0));

    DnsServersTest test({ QString("127.0.0.1:%1").arg(server.localPort()),
            QString("127.0.0.1:%1").arg(silentServer.localPort()) });
    test.setTimeout(500);

    QEventLoop loop;
    QObject::connect(&test, &DnsServersTest::finished, &loop, &QEventLoop::quit);

    test.start();
    ASSERT_FALSE(test.isFinished());

    loop.exec();

    const auto &results = test.results();
    ASSERT_EQ(results.size(), 2);

    ASSERT_EQ(results.at(0).status, DnsServerResult::StatusAnswered);
    ASSERT_EQ(results.at(0).rcode, ARES_RCODE_NXDOMAIN);
    ASSERT_FALSE(results.at(0).isNoError());
    ASSERT_TRUE(results.at(0).error.isEmpty());

    ASSERT_EQ(results.at(1).status, DnsServerResult::StatusTimeout);

    ASSERT_FALSE(test.isAllNoError());

    // The lines of the results with a text
    const auto timeoutText = [](const DnsServerResult &result) {
        return (result.status == DnsServerResult::StatusTimeout) ? QString("timeout") : QString();
    };
    ASSERT_EQ(test.resultLines(timeoutText, "adapters"),
            QStringList({ QString("127.0.0.1:%1: timeout").arg(silentServer.localPort()) }));

    // The adapters' DNS servers
    DnsServersTest adaptersTest({});
    ASSERT_EQ(adaptersTest.servers(), QStringList({ QString() }));

    adaptersTest.setResult(0, { .status = DnsServerResult::StatusTimeout });
    ASSERT_EQ(adaptersTest.resultLines(timeoutText, "adapters"),
            QStringList({ "adapters: timeout" }));
}

TEST_F(DnsUpstreamTest, serversTestLoop)
{
    // The forwarder's listener
    QUdpSocket listener;
    ASSERT_TRUE(listener.bind(QHostAddress::LocalHost, 0));

    // Another upstream server, not answering
    QUdpSocket silentServer;
    ASSERT_TRUE(silentServer.bind(QHostAddress::LocalHost, 0));

    DnsServersTest test({ QString("127.0.0.1:%1").arg(silentServer.localPort()),
            QString("127.0.0.1:%1").arg(listener.localPort()) });
    test.setTimeout(500);

    QEventLoop loop;
    QObject::connect(&test, &DnsServersTest::finished, &loop, &QEventLoop::quit);

    test.start();

    ASSERT_TRUE(listener.waitForReadyRead());

    DnsQuery query;
    ASSERT_TRUE(query.parse(listener.receiveDatagram().data()));

    // Another name of the same id isn't the test's query
    DnsQuery otherQuery;
    ASSERT_TRUE(otherQuery.parse(writeQuery(query.id(), "other.example", /*withOpt=*/false)));
    ASSERT_FALSE(test.checkLoopQuery(otherQuery));

    ASSERT_TRUE(test.checkLoopQuery(query));
    ASSERT_EQ(test.results().at(1).status, DnsServerResult::StatusLoop);

    // The repeated query keeps the result
    ASSERT_TRUE(test.checkLoopQuery(query));
    ASSERT_EQ(test.results().at(1).status, DnsServerResult::StatusLoop);

    loop.exec();

    ASSERT_EQ(test.results().at(0).status, DnsServerResult::StatusTimeout);
    ASSERT_EQ(test.results().at(1).status, DnsServerResult::StatusLoop);
    ASSERT_FALSE(test.isAllNoError());
}

TEST_F(DnsUpstreamTest, serversTestInvalid)
{
    // An invalid server: no server is asked
    DnsServersTest test({ "https://1.1.1.1/dns-query", "https://dns.example/dns-query" });

    QList<int> readyIndexes;
    QObject::connect(&test, &DnsServersTest::resultReady, &test,
            [&](int index) { readyIndexes.append(index); });

    test.start();
    ASSERT_TRUE(test.isFinished());
    ASSERT_EQ(readyIndexes, QList<int>({ 0, 1 }));

    const auto &results = test.results();
    ASSERT_EQ(results.at(0).status, DnsServerResult::StatusSkipped);
    ASSERT_EQ(results.at(1).status, DnsServerResult::StatusInvalid);

    // An invalid address
    DnsServersTest plainTest({ "1.1.1.1", "1.1.1.1:port" });
    plainTest.start();
    ASSERT_TRUE(plainTest.isFinished());
    ASSERT_EQ(plainTest.results().at(0).status, DnsServerResult::StatusSkipped);
    ASSERT_EQ(plainTest.results().at(1).status, DnsServerResult::StatusInvalid);
}

TEST_F(DnsUpstreamTest, serversTestMixed)
{
    // The servers of different protocols in any order: no server is asked
    const QList<QStringList> serversList = {
        { "https://1.1.1.1/dns-query", "9.9.9.9" },
        { "9.9.9.9", "https://1.1.1.1/dns-query" },
        { "https://1.1.1.1/dns-query", "h3://1.1.1.1/dns-query" },
    };

    for (const QStringList &servers : serversList) {
        DnsServersTest test(servers);
        test.start();
        ASSERT_TRUE(test.isFinished());

        for (const DnsServerResult &result : test.results()) {
            ASSERT_EQ(result.status, DnsServerResult::StatusMixed);
        }
    }
}

namespace {

DnsAnswer resolveServers(const QStringList &servers, const DnsRequest &request)
{
    const auto resolver = DnsResolver::create(servers);
    if (!resolver || !resolver->open(servers)) {
        ADD_FAILURE() << "Servers error: " << servers.join(' ').toStdString();
        return {};
    }

    QEventLoop loop;
    DnsAnswer resolvedAnswer;
    QObject::connect(resolver.get(), &DnsResolver::resolved, &loop,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                resolvedAnswer = answer;
                loop.quit();
            });

    resolver->resolve(request);
    loop.exec();

    return resolvedAnswer;
}

}

// Asks each server of the DNS providers: run it manually, with the network
TEST_F(DnsUpstreamTest, DISABLED_providersServers)
{
    Q_INIT_RESOURCE(dns_provider);

    const auto providers = DnsProvider::readList();
    ASSERT_FALSE(providers.isEmpty());

    DnsRequest request;
    ASSERT_TRUE(request.query.parse(writeQuery(0x3333, "example.com", /*withOpt=*/false)));

    for (const DnsProvider &provider : providers) {
        for (const QString &server : provider.servers) {
            SCOPED_TRACE(qPrintable(provider.title + ": " + server));

            const DnsAnswer answer = resolveServers({ server }, request);

            const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
            ASSERT_NE(record, nullptr);
            ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_NOERROR);
            ASSERT_FALSE(answer.addresses().isEmpty());
        }
    }
}

#if !defined(FORT_WIN7_COMPAT)
TEST_F(DnsUpstreamTest, DISABLED_http3Resolver)
{
    DnsRequest request;
    ASSERT_TRUE(request.query.parse(writeQuery(0x4444, "example.com", /*withOpt=*/false)));

    // The next server is asked after the unreachable one's handshake timeout
    {
        const DnsAnswer answer = resolveServers(
                { "h3://192.0.2.1/dns-query", "h3://dns.quad9.net/dns-query?ip=9.9.9.9" }, request);
        ASSERT_TRUE(answer.error().isEmpty()) << qPrintable(answer.error());

        const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
        ASSERT_NE(record, nullptr);
        ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x4444);
        ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_NOERROR);
        ASSERT_FALSE(answer.addresses().isEmpty());
    }

    // A server without HTTP/3 fails
    {
        const DnsAnswer answer =
                resolveServers({ "h3://doh.opendns.com/dns-query?ip=208.67.222.222" }, request);
        ASSERT_FALSE(answer.error().isEmpty());
    }
}
#endif
