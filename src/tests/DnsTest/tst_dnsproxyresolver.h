#pragma once

#include <QEventLoop>
#include <QTest>
#include <QTimer>
#include <QtEndian>

#include <mutex>

#include <ares.h>

#include <googletest.h>

#include <dns/dnsanswer.h>
#include <dns/dnsproxyresolver.h>
#include <dns/dnsutil.h>
#include <util/net/netformatutil.h>

#include "../ProxyTest/fakeproxy.h"
#include "dnstestutil.h"

class DnsProxyResolverTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void DnsProxyResolverTest::SetUp() { }

void DnsProxyResolverTest::TearDown() { }

namespace {

// Answers the DNS queries by TCP in the tunnel with an address
class FakeDnsProxy : public FakeProxy
{
public:
    using FakeProxy::FakeProxy;
    ~FakeDnsProxy() override { wait(); }

    // The received queries
    QList<QByteArray> queries() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_queries;
    }

public:
    bool silentServer = false; // doesn't answer
    int answersPerConn = 0; // then closes the connection, 0: unlimited

protected:
    void serveTunnel(SOCKET socket) override
    {
        int answersCount = 0;

        for (;;) {
            const QByteArray length = TestSocket::recvExact(socket, 2);
            if (length.isEmpty())
                return;

            const QByteArray query =
                    TestSocket::recvExact(socket, qFromBigEndian<quint16>(length.constData()));
            if (query.isEmpty())
                return;

            addQuery(query);

            if (silentServer)
                continue;

            const QByteArray answer = writeAddressAnswer(query);

            QByteArray message(2, Qt::Uninitialized);
            qToBigEndian(quint16(answer.size()), message.data());

            TestSocket::sendAll(socket, message + answer);

            if (++answersCount == answersPerConn) {
                shutdown(socket, SD_SEND);
                waitClose(socket);
                return;
            }
        }
    }

private:
    void addQuery(const QByteArray &query)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_queries.append(query);
    }

private:
    mutable std::mutex m_mutex;
    QList<QByteArray> m_queries;
};

DnsRequest createRequest(quint16 id, const char *name)
{
    DnsRequest request;
    request.query.parse(writeQuery(id, name, /*withOpt=*/false));
    return request;
}

// Resolves the queries at once, returns their answers in the order of their resolving
QList<DnsAnswer> resolveQueries(DnsResolver &resolver, const QList<DnsRequest> &requests)
{
    QList<DnsAnswer> answers;

    QEventLoop loop;
    QObject::connect(&resolver, &DnsResolver::resolved, &loop,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                answers.append(answer);

                if (answers.size() == requests.size()) {
                    loop.quit();
                }
            });

    // Not to hang on the failure
    QTimer::singleShot(3 * DnsServersResolver::requestTimeout, &loop, &QEventLoop::quit);

    for (const DnsRequest &request : requests) {
        resolver.resolve(request);
    }

    // The failed proxy may be answered at once
    if (answers.size() < requests.size()) {
        loop.exec();
    }

    return answers;
}

DnsAnswer resolveQuery(DnsResolver &resolver, const DnsRequest &request)
{
    return resolveQueries(resolver, { request }).value(0);
}

quint16 answerId(const DnsAnswer &answer)
{
    const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());

    return record ? ares_dns_record_get_id(record.get()) : 0;
}

void checkAddressAnswer(const DnsAnswer &answer)
{
    ASSERT_EQ(answer.rcode(), ARES_RCODE_NOERROR);
    ASSERT_EQ(answer.addresses().ip4Array(),
            QVector<quint32>({ NetFormatUtil::textToIp4("1.2.3.4") }));
    ASSERT_TRUE(answer.error().isEmpty());
}

void checkRefusedAnswer(const DnsAnswer &answer, quint16 id)
{
    ASSERT_EQ(answer.rcode(), ARES_RCODE_REFUSED);
    ASSERT_EQ(answerId(answer), id);
}

}

TEST_F(DnsProxyResolverTest, servers)
{
    const QList<ProxyTarget> servers = DnsProxyResolver::parseServers(
            { "192.0.2.1", "192.0.2.2:5353", "2001:db8::1", "[2001:db8::2]:53" });
    ASSERT_EQ(servers.size(), 4);

    ASSERT_EQ(servers.at(0).address, QHostAddress("192.0.2.1"));
    ASSERT_EQ(servers.at(0).port, 53);
    ASSERT_EQ(servers.at(1).address, QHostAddress("192.0.2.2"));
    ASSERT_EQ(servers.at(1).port, 5353);
    ASSERT_EQ(servers.at(2).address, QHostAddress("2001:db8::1"));
    ASSERT_EQ(servers.at(2).port, 53);
    ASSERT_EQ(servers.at(3).address, QHostAddress("2001:db8::2"));
    ASSERT_EQ(servers.at(3).port, 53);

    // A link-local server with its scope
    const QList<ProxyTarget> linkServers = DnsProxyResolver::parseServers({ "[fe80::1%5]:5353" });
    ASSERT_EQ(linkServers.size(), 1);
    ASSERT_EQ(linkServers.at(0).address, QHostAddress("fe80::1%5"));
    ASSERT_EQ(linkServers.at(0).port, 5353);

    // A wrong server
    ASSERT_TRUE(DnsProxyResolver::parseServers({ "192.0.2.1", "dns.example" }).isEmpty());
    ASSERT_TRUE(DnsProxyResolver::parseServers({ "dns.example:53" }).isEmpty());
    ASSERT_TRUE(DnsProxyResolver::parseServers({ "192.0.2.1:0" }).isEmpty());
    ASSERT_TRUE(DnsProxyResolver::parseServers({ "192.0.2.1:dns" }).isEmpty());
    ASSERT_TRUE(DnsProxyResolver::parseServers({ "https://1.1.1.1/dns-query" }).isEmpty());

    // The adapters' DNS servers aren't asked through the proxy
    DnsProxyResolver resolver;
    ASSERT_FALSE(resolver.open({}));
    ASSERT_TRUE(resolver.open({ "192.0.2.1" }));
}

TEST_F(DnsProxyResolverTest, socks5)
{
    FakeDnsProxy fakeProxy({ .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    {
        DnsProxyResolver resolver;
        resolver.setProxy(fakeProxy.server());
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        const QList<DnsAnswer> answers = resolveQueries(resolver,
                { createRequest(0x1111, "a.example"), createRequest(0x2222, "b.example") });
        ASSERT_EQ(answers.size(), 2);

        // The clients' ids
        QList<quint16> ids;
        for (const DnsAnswer &answer : answers) {
            checkAddressAnswer(answer);
            ids.append(answerId(answer));
        }
        std::sort(ids.begin(), ids.end());
        ASSERT_EQ(ids, QList<quint16>({ 0x1111, 0x2222 }));

        // By one connection
        ASSERT_FALSE(fakeProxy.hasPendingConn());

        // Reused
        checkAddressAnswer(resolveQuery(resolver, createRequest(0x3333, "c.example")));
        ASSERT_FALSE(fakeProxy.hasPendingConn());
    }

    fakeProxy.wait();

    // To the server's port 53
    ASSERT_EQ(fakeProxy.request(), QByteArray::fromHex("c00002010035"));

    // The connection's own ids
    const QList<QByteArray> queries = fakeProxy.queries();
    ASSERT_EQ(queries.size(), 3);

    QSet<quint16> queryIds;
    for (const QByteArray &queryData : queries) {
        DnsQuery query;
        ASSERT_TRUE(query.parse(queryData));
        queryIds.insert(query.id());
    }
    ASSERT_EQ(queryIds.size(), 3);
}

TEST_F(DnsProxyResolverTest, http)
{
    FakeDnsProxy fakeProxy({ .type = ProxyTypeHttp, .userName = "user", .password = "pass" });
    ASSERT_TRUE(fakeProxy.start());

    {
        DnsProxyResolver resolver;
        resolver.setProxy(fakeProxy.server());
        ASSERT_TRUE(resolver.open({ "[2001:db8::1]:5353" }));

        checkAddressAnswer(resolveQuery(resolver, createRequest(0x1111, "a.example")));
    }

    fakeProxy.wait();
    ASSERT_TRUE(fakeProxy.request().startsWith("CONNECT [2001:db8::1]:5353 HTTP/1.1\r\n"));
}

TEST_F(DnsProxyResolverTest, proxyFailed)
{
    // Unresolved
    {
        ProxyServer proxy;
        proxy.host = "proxy.example";
        proxy.port = 1080;

        DnsProxyResolver resolver;
        resolver.setProxy(proxy);
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        const DnsAnswer answer = resolveQuery(resolver, createRequest(0x1111, "a.example"));
        checkRefusedAnswer(answer, 0x1111);
        ASSERT_EQ(answer.error(), "No proxy addresses");
    }

    // Not listening
    {
        ProxyServer proxy;
        proxy.port = 1;
        proxy.host = "127.0.0.1";
        proxy.addresses = { QHostAddress::LocalHost };

        DnsProxyResolver resolver;
        resolver.setProxy(proxy);
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        // Windows retries the refused connection for ~2 s, a timeout is possible
        const DnsAnswer answer = resolveQuery(resolver, createRequest(0x2222, "a.example"));
        checkRefusedAnswer(answer, 0x2222);
        ASSERT_TRUE(answer.error().startsWith("Proxy connection "));
    }

    // The other servers aren't asked: the way through the proxy failed
    {
        FakeDnsProxy fakeProxy({ .userName = "user", .password = "pass" });
        ASSERT_TRUE(fakeProxy.start());

        ProxyServer proxy = fakeProxy.server();
        proxy.password = "wrong";

        DnsProxyResolver resolver;
        resolver.setProxy(proxy);
        ASSERT_TRUE(resolver.open({ "192.0.2.1", "192.0.2.2" }));

        const DnsAnswer answer = resolveQuery(resolver, createRequest(0x3333, "a.example"));
        checkRefusedAnswer(answer, 0x3333);
        ASSERT_EQ(answer.error(), "SOCKS5 authentication failed");

        ASSERT_FALSE(fakeProxy.hasPendingConn());
    }
}

TEST_F(DnsProxyResolverTest, targetFailed)
{
    // The next server
    {
        FakeDnsProxy fakeProxy({ .connsCount = 2,
                .socks5Reply = 0x04,
                .failedTarget = QByteArray::fromHex("c00002010035") });
        ASSERT_TRUE(fakeProxy.start());

        {
            DnsProxyResolver resolver;
            resolver.setProxy(fakeProxy.server());
            ASSERT_TRUE(resolver.open({ "192.0.2.1", "192.0.2.2" }));

            checkAddressAnswer(resolveQuery(resolver, createRequest(0x1111, "a.example")));
        }

        fakeProxy.wait();
        ASSERT_EQ(fakeProxy.request(), QByteArray::fromHex("c00002020035"));
    }

    // No server
    {
        FakeDnsProxy fakeProxy({ .socks5Reply = 0x05 });
        ASSERT_TRUE(fakeProxy.start());

        DnsProxyResolver resolver;
        resolver.setProxy(fakeProxy.server());
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        const DnsAnswer answer = resolveQuery(resolver, createRequest(0x2222, "a.example"));
        checkRefusedAnswer(answer, 0x2222);
        ASSERT_TRUE(answer.error().startsWith("Target error: "));
    }
}

TEST_F(DnsProxyResolverTest, connClosed)
{
    FakeDnsProxy fakeProxy({ .connsCount = 2 });
    fakeProxy.answersPerConn = 1;
    ASSERT_TRUE(fakeProxy.start());

    {
        DnsProxyResolver resolver;
        resolver.setProxy(fakeProxy.server());
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        // The 2nd query is resent by a new connection
        const QList<DnsAnswer> answers = resolveQueries(resolver,
                { createRequest(0x1111, "a.example"), createRequest(0x2222, "b.example") });
        ASSERT_EQ(answers.size(), 2);

        for (const DnsAnswer &answer : answers) {
            checkAddressAnswer(answer);
        }
    }

    fakeProxy.wait();
    ASSERT_EQ(fakeProxy.queries().size(), 2);
}

TEST_F(DnsProxyResolverTest, proxyChanged)
{
    FakeDnsProxy silentProxy(FakeProxy::Options {});
    silentProxy.silentServer = true;
    ASSERT_TRUE(silentProxy.start());

    FakeDnsProxy fakeProxy(FakeProxy::Options {});
    ASSERT_TRUE(fakeProxy.start());

    {
        DnsProxyResolver resolver;
        resolver.setProxy(silentProxy.server());
        ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

        QTimer::singleShot(0, &resolver, [&] {
            ASSERT_TRUE(QTest::qWaitFor([&] { return !silentProxy.queries().isEmpty(); }));

            // The pending query is resent by the new proxy
            resolver.setProxy(fakeProxy.server(/*id=*/2));
        });

        checkAddressAnswer(resolveQuery(resolver, createRequest(0x1111, "a.example")));
    }

    ASSERT_EQ(fakeProxy.queries().size(), 1);
}

TEST_F(DnsProxyResolverTest, timeout)
{
    FakeDnsProxy fakeProxy(FakeProxy::Options {});
    fakeProxy.silentServer = true;
    ASSERT_TRUE(fakeProxy.start());

    DnsProxyResolver resolver;
    resolver.setProxy(fakeProxy.server());
    ASSERT_TRUE(resolver.open({ "192.0.2.1" }));

    QTimer::singleShot(0, &resolver, [&] {
        ASSERT_TRUE(QTest::qWaitFor([&] { return !fakeProxy.queries().isEmpty(); }));

        // The forwarder's own query is a loop
        DnsQuery ownQuery;
        ASSERT_TRUE(ownQuery.parse(fakeProxy.queries().constFirst()));
        ASSERT_TRUE(resolver.isOwnQuery(ownQuery));

        DnsQuery otherQuery;
        ASSERT_TRUE(otherQuery.parse(writeQuery(ownQuery.id(), "b.example", /*withOpt=*/false)));
        ASSERT_FALSE(resolver.isOwnQuery(otherQuery));
    });

    const DnsAnswer answer = resolveQuery(resolver, createRequest(0x1111, "a.example"));
    checkRefusedAnswer(answer, 0x1111);
    ASSERT_EQ(answer.error(), "Timeout of the answer");
}
