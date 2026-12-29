#pragma once

#include <QEventLoop>
#include <QThread>
#include <QTimer>

#include <ares.h>

#include <googletest.h>

#include <dns/dnsetwlistener.h>
#include <dns/dnsproxyrouter.h>
#include <dns/hostzonesdb.h>
#include <util/net/hostrange.h>

#include "tst_dnsproxyresolver.h"

class DnsProxyRouterTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void open();

    // The query's sent event with the process comes first: routed at once
    void resolveByProcess(quint16 id, const char *name, quint32 pid);
    // Waits for the process
    void resolvePending(quint16 id, const char *name, quint16 clientPort = 0);
    void timeoutPending();

    bool isDirect(quint16 id) const { return m_directIds.contains(id); }

    // Through the Proxy without the addresses: "No proxy addresses"; not listed: "No proxy"
    QString refusedError(quint16 id) const;

protected:
    bool m_eventsOpened = true;
    bool m_queryEventsEnabled = false;
    bool m_queryEventsFailed = false; // of the next enabling
    bool m_sessionLost = false;

    int m_clientProcessReads = 0;
    int m_procProxyReads = 0;
    int m_flushRequests = 0;
    int m_errorChanges = 0;

    quint32 m_proxyDnsMask = ProxyServer::idBit(1);

    FORT_CONF_PROXIES m_proxyMasks {};

    ProxyTarget m_procProxyServer; // of the last read

    QHash<quint16, quint32> m_clientPids; // by the clients' ports

    QHash<quint32, quint8> m_procProxyIds; // a process not listed: the read fails

    QList<ProxyServer> m_proxies;

    QList<quint16> m_directIds;
    QList<DnsAnswer> m_answers;

    HostZonesDb m_hostZonesDb { ":memory:" };
    DnsProxyRouter m_router { m_hostZonesDb };
};

namespace {

inline constexpr quint16 routerTypeA = 1;

// Without the addresses: its resolver refuses the queries at once
ProxyServer routerProxy(quint8 id, quint16 port = 1080)
{
    ProxyServer proxy;
    proxy.id = id;
    proxy.port = port;
    proxy.host = "proxy.test";

    return proxy;
}

}

void DnsProxyRouterTest::SetUp()
{
    DnsProxyRouter::Funcs funcs;

    funcs.proxyDnsMask = [&] { return m_proxyDnsMask; };
    funcs.proxyMasks = [&]() -> const FORT_CONF_PROXIES & { return m_proxyMasks; };
    funcs.proxies = [&] { return m_proxies; };
    funcs.clientProcessId = [&](const DnsClient &client) {
        ++m_clientProcessReads;
        return m_clientPids.value(client.port);
    };
    funcs.procProxyId = [&](quint32 pid, const ProxyTarget &server) -> std::optional<quint8> {
        ++m_procProxyReads;
        m_procProxyServer = server;

        const auto it = m_procProxyIds.constFind(pid);
        if (it == m_procProxyIds.cend())
            return {};

        return *it;
    };

    funcs.isEventsOpened = [&] { return m_eventsOpened; };
    funcs.setQueryEventsEnabled = [&](bool v) {
        m_queryEventsEnabled = v;
        return !m_queryEventsFailed;
    };
    funcs.isSessionLost = [&] { return m_sessionLost; };

    m_router.setFuncs(funcs);

    QObject::connect(&m_router, &DnsProxyRouter::flushRequested, [&] { ++m_flushRequests; });
    QObject::connect(&m_router, &DnsProxyRouter::errorChanged, [&] { ++m_errorChanges; });
    QObject::connect(&m_router, &DnsProxyRouter::routedDirectly,
            [&](const DnsRequest &request) { m_directIds.append(request.query.id()); });
    QObject::connect(&m_router, &DnsProxyRouter::resolved,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                m_answers.append(answer);
            });

    m_proxies = { routerProxy(1) };

    ASSERT_TRUE(m_hostZonesDb.open());
}

void DnsProxyRouterTest::TearDown()
{
    m_router.close();
}

void DnsProxyRouterTest::open()
{
    m_router.update();
    m_router.open({ "192.0.2.53" });
}

void DnsProxyRouterTest::resolveByProcess(quint16 id, const char *name, quint32 pid)
{
    m_router.addQueryEvent({
            .isSent = true,
            .type = routerTypeA,
            .pid = pid,
            .timeUs = DnsEtwListener::currentTimeUs(),
            .name = name,
    });

    m_router.resolve(createRequest(id, name));
}

void DnsProxyRouterTest::resolvePending(quint16 id, const char *name, quint16 clientPort)
{
    DnsRequest request = createRequest(id, name);
    request.client.port = clientPort;

    m_router.resolve(request);
}

// The matcher's timeout: 5 ms and 2 rounds
void DnsProxyRouterTest::timeoutPending()
{
    QThread::msleep(6);

    m_router.onFlushed();
    m_router.onFlushed();
}

QString DnsProxyRouterTest::refusedError(quint16 id) const
{
    for (const DnsAnswer &answer : m_answers) {
        if (answerId(answer) == id && answer.rcode() == ARES_RCODE_REFUSED) {
            return answer.error();
        }
    }

    return {};
}

TEST_F(DnsProxyRouterTest, enabled)
{
    open();

    ASSERT_TRUE(m_router.isEnabled());
    ASSERT_TRUE(m_queryEventsEnabled);
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);

    // No Proxy takes the DNS queries: the events aren't needed
    m_proxyDnsMask = 0;
    m_router.update();

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_FALSE(m_queryEventsEnabled);

    m_proxyDnsMask = ProxyServer::idBit(1);
    m_router.update();

    ASSERT_TRUE(m_router.isEnabled());

    m_router.close();

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_FALSE(m_queryEventsEnabled);
}

TEST_F(DnsProxyRouterTest, routeByProcess)
{
    m_procProxyIds = { { 100, 1 }, { 200, 0 }, { 300, 2 } };

    open();

    resolveByProcess(1, "a.example", 100);
    ASSERT_EQ(refusedError(1), "No proxy addresses");
    ASSERT_NE(m_router.createdProxyResolver(1), nullptr);
    ASSERT_EQ(m_clientProcessReads, 0);

    // Of the first server, for the Proxy's networks
    ASSERT_EQ(m_procProxyServer.address, QHostAddress("192.0.2.53"));
    ASSERT_EQ(m_procProxyServer.port, 53);

    // No Proxy
    resolveByProcess(2, "b.example", 200);
    ASSERT_TRUE(isDirect(2));

    // The Proxy doesn't take the DNS queries
    resolveByProcess(3, "c.example", 300);
    ASSERT_TRUE(isDirect(3));

    // The read failed
    resolveByProcess(4, "d.example", 400);
    ASSERT_TRUE(isDirect(4));

    ASSERT_EQ(m_answers.size(), 1);
}

TEST_F(DnsProxyRouterTest, noProcessDirect)
{
    m_procProxyIds = { { 100, 1 } };

    open();

    resolvePending(1, "a.example");
    ASSERT_GT(m_flushRequests, 0);
    ASSERT_FALSE(isDirect(1));

    timeoutPending();
    ASSERT_TRUE(isDirect(1));
    ASSERT_EQ(m_procProxyReads, 0);
}

TEST_F(DnsProxyRouterTest, routeByClientProcess)
{
    m_clientPids = { { 5001, 100 }, { 5002, 200 }, { 5003, 400 } };
    m_procProxyIds = { { 100, 1 }, { 200, 0 } };

    open();

    resolvePending(1, "a.example", 5001);
    ASSERT_EQ(m_clientProcessReads, 0);

    resolvePending(2, "b.example", 5002);
    resolvePending(3, "c.example", 5003);
    resolvePending(4, "d.example", 5004);
    timeoutPending();

    ASSERT_EQ(m_clientProcessReads, 4);
    ASSERT_EQ(refusedError(1), "No proxy addresses");

    // No Proxy, the Proxy's read failed, the client isn't found
    ASSERT_EQ(m_directIds, QList<quint16>({ 2, 3, 4 }));
    ASSERT_EQ(m_procProxyReads, 3);
}

TEST_F(DnsProxyRouterTest, proxyNotListed)
{
    m_procProxyIds = { { 100, 1 } };
    m_proxies.clear();

    open();

    resolveByProcess(0x1234, "a.example", 100);
    ASSERT_EQ(refusedError(0x1234), "No proxy");
    ASSERT_EQ(m_router.createdProxyResolver(1), nullptr);
}

TEST_F(DnsProxyRouterTest, proxyZonesByName)
{
    HostRange hostRange;
    ASSERT_TRUE(hostRange.fromText("zone.example"));
    ASSERT_TRUE(m_hostZonesDb.setZone(1, "c1", hostRange));
    m_hostZonesDb.setEnabledMask(0b1);

    m_procProxyIds = { { 100, 1 } };

    open();

    // Only to the Hosts Zone
    m_proxyMasks.zones[0] = { .accept_mask = 0b1 };

    resolveByProcess(1, "zone.example", 100);
    ASSERT_EQ(refusedError(1), "No proxy addresses");

    resolveByProcess(2, "other.example", 100);
    ASSERT_TRUE(isDirect(2));

    // Not to the Hosts Zone
    m_proxyMasks.zones[0] = { .reject_mask = 0b1 };

    resolveByProcess(3, "zone.example", 100);
    ASSERT_TRUE(isDirect(3));

    resolveByProcess(4, "other.example", 100);
    ASSERT_EQ(refusedError(4), "No proxy addresses");
}

TEST_F(DnsProxyRouterTest, disableSendsPendingDirectly)
{
    open();

    resolvePending(1, "a.example");
    resolvePending(2, "b.example");

    m_proxyDnsMask = 0;
    m_router.update();

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_EQ(m_directIds, QList<quint16>({ 1, 2 }));
}

TEST_F(DnsProxyRouterTest, closeDropsPending)
{
    open();

    resolvePending(1, "a.example");

    m_router.close();
    m_router.onFlushed();

    ASSERT_TRUE(m_directIds.isEmpty());
    ASSERT_TRUE(m_answers.isEmpty());
}

TEST_F(DnsProxyRouterTest, proxyResolvers)
{
    m_procProxyIds = { { 100, 1 } };
    m_proxyDnsMask = ProxyServer::idBit(1) | ProxyServer::idBit(2);

    open();

    resolveByProcess(1, "a.example", 100);
    ASSERT_NE(m_router.createdProxyResolver(1), nullptr);

    // The Proxy's server changed
    m_proxies = { routerProxy(1, 1081) };
    m_router.updateProxyResolvers();

    ASSERT_NE(m_router.createdProxyResolver(1), nullptr);
    ASSERT_EQ(m_router.createdProxyResolver(1)->proxy().port, 1081);

    // The Proxy is removed
    m_proxies.clear();
    m_router.updateProxyResolvers();

    ASSERT_EQ(m_router.createdProxyResolver(1), nullptr);

    m_proxies = { routerProxy(1) };

    resolveByProcess(2, "b.example", 100);
    ASSERT_NE(m_router.createdProxyResolver(1), nullptr);

    // Its DNS option is turned off: another Proxy keeps the routing
    m_proxyDnsMask = ProxyServer::idBit(2);
    m_router.update();

    ASSERT_TRUE(m_router.isEnabled());
    ASSERT_EQ(m_router.createdProxyResolver(1), nullptr);

    resolveByProcess(3, "c.example", 100);
    ASSERT_TRUE(isDirect(3));
}

TEST_F(DnsProxyRouterTest, throughProxy)
{
    FakeDnsProxy fakeProxy(FakeProxy::Options {});
    ASSERT_TRUE(fakeProxy.start());

    m_proxies = { fakeProxy.server(1) };
    m_procProxyIds = { { 100, 1 } };

    open();

    QEventLoop loop;
    QObject::connect(&m_router, &DnsProxyRouter::resolved, &loop, &QEventLoop::quit);
    QTimer::singleShot(3 * DnsServersResolver::requestTimeout, &loop, &QEventLoop::quit);

    resolveByProcess(0x1111, "a.example", 100);
    loop.exec();

    ASSERT_EQ(m_answers.size(), 1);
    ASSERT_EQ(answerId(m_answers.at(0)), 0x1111);
    checkAddressAnswer(m_answers.at(0));

    m_router.close();
}

TEST_F(DnsProxyRouterTest, error)
{
    // No plain servers
    m_router.update();
    m_router.open({ "https://1.1.1.1/dns-query" });

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoServers);
    ASSERT_EQ(m_errorChanges, 1);

    m_router.close();
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);

    // The listener isn't opened
    m_eventsOpened = false;
    open();

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);

    m_router.close();
    m_eventsOpened = true;

    // The query events aren't enabled
    m_queryEventsFailed = true;
    open();

    ASSERT_TRUE(m_router.isEnabled());
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);

    m_router.close();
    m_queryEventsFailed = false;

    // The session is lost, then reopened
    open();
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);

    m_sessionLost = true;
    m_router.updateState();
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);

    m_sessionLost = false;
    m_router.updateState();
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);

    // No Proxy takes the DNS queries
    m_sessionLost = true;
    m_proxyDnsMask = 0;
    m_router.update();
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);
}

TEST_F(DnsProxyRouterTest, procProxyChanged)
{
    m_procProxyIds = { { 100, 1 } };

    open();

    resolveByProcess(1, "a.example", 100);
    ASSERT_EQ(refusedError(1), "No proxy addresses");

    // The process's Program has no Proxy now: read by the next query
    m_procProxyIds = { { 100, 0 } };

    resolveByProcess(2, "b.example", 100);
    ASSERT_TRUE(isDirect(2));
}

TEST_F(DnsProxyRouterTest, noQueryEventsDirect)
{
    m_queryEventsFailed = true;
    open();

    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);

    // At once, without the flushes
    resolvePending(1, "a.example");
    ASSERT_TRUE(isDirect(1));
    ASSERT_EQ(m_flushRequests, 0);

    // The enabling is retried by the next query
    m_queryEventsEnabled = false;
    m_queryEventsFailed = false;

    resolvePending(2, "b.example");
    ASSERT_TRUE(isDirect(2));
    ASSERT_TRUE(m_queryEventsEnabled);
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);

    resolvePending(3, "c.example");
    ASSERT_FALSE(isDirect(3));
    ASSERT_GT(m_flushRequests, 0);
}

TEST_F(DnsProxyRouterTest, sessionLost)
{
    open();

    resolvePending(1, "a.example");
    ASSERT_FALSE(isDirect(1));

    // The waiting queries go directly at once
    m_sessionLost = true;
    m_router.updateState();

    ASSERT_TRUE(m_router.isEnabled());
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);
    ASSERT_EQ(m_directIds, QList<quint16>({ 1 }));

    resolvePending(2, "b.example");
    ASSERT_TRUE(isDirect(2));

    // Not routed again by the matcher's timeout
    timeoutPending();
    ASSERT_EQ(m_directIds, QList<quint16>({ 1, 2 }));

    // The reopened session keeps the query events
    m_sessionLost = false;
    m_router.updateState();

    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);
    ASSERT_TRUE(m_queryEventsEnabled);

    resolvePending(3, "c.example");
    ASSERT_FALSE(isDirect(3));

    // The reopen failed: the listener is closed
    m_sessionLost = true;
    m_eventsOpened = false;
    m_router.updateState();

    ASSERT_FALSE(m_router.isEnabled());
    ASSERT_FALSE(m_queryEventsEnabled);
    ASSERT_TRUE(isDirect(3));
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNoEvents);

    // Reopened
    m_sessionLost = false;
    m_eventsOpened = true;
    m_router.updateState();

    ASSERT_TRUE(m_router.isEnabled());
    ASSERT_TRUE(m_queryEventsEnabled);
    ASSERT_EQ(m_router.error(), DnsProxyRouter::ErrorNone);
}
