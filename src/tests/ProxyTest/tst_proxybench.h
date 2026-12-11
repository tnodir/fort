#pragma once

#include <googletest.h>

#include <QElapsedTimer>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include <proxy/proxyrelay.h>
#include <proxy/proxyrelayutil.h>

#include <psapi.h>
#include <tlhelp32.h>

#include "fakeproxy.h"

namespace {

inline constexpr int benchChunkSize = 64 * 1024;

int envInt(const char *name, int defaultValue)
{
    const QByteArray value = qgetenv(name);

    return value.isEmpty() ? defaultValue : value.toInt();
}

quint64 fileTimeTo100ns(const FILETIME &ft)
{
    return (quint64(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

double processCpuSecs()
{
    FILETIME creation, exit, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);

    return double(fileTimeTo100ns(kernel) + fileTimeTo100ns(user)) / 1e7;
}

double threadCpuSecs(HANDLE thread)
{
    if (!thread)
        return 0;

    FILETIME creation, exit, kernel, user;
    GetThreadTimes(thread, &creation, &exit, &kernel, &user);

    return double(fileTimeTo100ns(kernel) + fileTimeTo100ns(user)) / 1e7;
}

std::vector<DWORD> processThreadIds()
{
    std::vector<DWORD> ids;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = { .dwSize = sizeof(te) };

    const DWORD pid = GetCurrentProcessId();

    for (BOOL ok = Thread32First(snapshot, &te); ok; ok = Thread32Next(snapshot, &te)) {
        if (te.th32OwnerProcessID == pid) {
            ids.push_back(te.th32ThreadID);
        }
    }

    CloseHandle(snapshot);

    std::sort(ids.begin(), ids.end());

    return ids;
}

struct MemInfo
{
    qint64 privateUsage = 0;
    qint64 workingSet = 0;
};

MemInfo memInfo()
{
    PROCESS_MEMORY_COUNTERS_EX pmc = { .cb = sizeof(pmc) };
    GetProcessMemoryInfo(
            GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pmc), sizeof(pmc));

    return { qint64(pmc.PrivateUsage), qint64(pmc.WorkingSetSize) };
}

bool benchSocks5Handshake(SOCKET socket)
{
    // Greeting without auth: 05 01 00
    if (TestSocket::recvExact(socket, 3).isEmpty())
        return false;

    if (!TestSocket::sendAll(socket, QByteArray::fromHex("0500")))
        return false;

    // Connect of an IPv4 address: 05 01 00 01 + 4 + 2
    if (TestSocket::recvExact(socket, 10).isEmpty())
        return false;

    return TestSocket::sendAll(socket, QByteArray::fromHex("05000001000000000000"));
}

// Receives and sends in parallel: the reader's chunks are queued to the sender
void benchEcho(SOCKET socket)
{
    constexpr int maxQueued = 16;

    std::mutex mutex;
    std::condition_variable cv;
    std::deque<QByteArray> queue;
    bool eof = false;

    std::thread sender([&] {
        for (;;) {
            QByteArray chunk;
            {
                std::unique_lock lock(mutex);
                cv.wait(lock, [&] { return eof || !queue.empty(); });
                if (queue.empty())
                    break;
                chunk = std::move(queue.front());
                queue.pop_front();
            }
            cv.notify_all();

            if (!TestSocket::sendAll(socket, chunk))
                break;
        }
        shutdown(socket, SD_SEND);
    });

    for (;;) {
        QByteArray chunk(benchChunkSize, Qt::Uninitialized);

        const int n = recv(socket, chunk.data(), benchChunkSize, 0);
        if (n <= 0)
            break;

        chunk.truncate(n);

        std::unique_lock lock(mutex);
        cv.wait(lock, [&] { return queue.size() < maxQueued; });
        queue.push_back(std::move(chunk));
        cv.notify_all();
    }

    {
        std::lock_guard lock(mutex);
        eof = true;
    }
    cv.notify_all();

    sender.join();
}

// Accepts many connections: echoes each in its own thread,
// or in the idle mode passes the handshake and a ping's echo, then holds the connection
class BenchProxy
{
public:
    explicit BenchProxy(bool socks, bool idle) : m_socks(socks), m_idle(idle) { }
    ~BenchProxy() { stop(); }

    quint16 port() const { return m_port; }

    bool start()
    {
        m_socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if (!ProxyRelayUtil::bindAddress(m_socket, QHostAddress::LocalHost)
                || listen(m_socket, SOMAXCONN) != 0)
            return false;

        m_port = ProxyRelayUtil::localPort(m_socket);

        m_thread = std::thread([this] { acceptLoop(); });

        return true;
    }

    void stop()
    {
        ProxyRelayUtil::closeSocket(m_socket);

        if (m_thread.joinable()) {
            m_thread.join();
        }

        for (std::thread &thread : m_threads) {
            thread.join();
        }
        m_threads.clear();

        for (SOCKET &socket : m_sockets) {
            ProxyRelayUtil::closeSocket(socket);
        }
        m_sockets.clear();
    }

private:
    void acceptLoop()
    {
        for (;;) {
            SOCKET socket = accept(m_socket, nullptr, nullptr);
            if (socket == INVALID_SOCKET)
                break;

            if (m_idle) {
                holdIdle(socket);
            } else {
                m_threads.emplace_back([this, socket] { serveEcho(socket); });
            }
        }
    }

    void holdIdle(SOCKET socket)
    {
        const bool ok = (!m_socks || benchSocks5Handshake(socket))
                && TestSocket::sendAll(socket, TestSocket::recvExact(socket, 4));

        if (ok) {
            m_sockets.push_back(socket);
        } else {
            ProxyRelayUtil::closeSocket(socket);
        }
    }

    void serveEcho(SOCKET socket)
    {
        if (!m_socks || benchSocks5Handshake(socket)) {
            benchEcho(socket);
        }

        ProxyRelayUtil::closeSocket(socket);
    }

private:
    bool m_socks = true;
    bool m_idle = false;

    quint16 m_port = 0;

    SOCKET m_socket = INVALID_SOCKET;

    std::thread m_thread;
    std::vector<std::thread> m_threads;
    std::vector<SOCKET> m_sockets;
};

class BenchRelay : public ProxyRelay
{
public:
    bool queryRedirect(qintptr socket, ProxyRedirect &redirect) const override
    {
        Q_UNUSED(socket);

        redirect.proxyId = 1;
        redirect.processId = 1234;
        redirect.target.address = QHostAddress("10.1.2.3");
        redirect.target.port = 443;
        return true;
    }
};

}

class ProxyBenchTest : public Test
{
protected:
    void TearDown() override
    {
        for (SOCKET &socket : m_clients) {
            ProxyRelayUtil::closeSocket(socket);
        }

        m_relay.stop();

        if (m_relayThread) {
            CloseHandle(m_relayThread);
        }
    }

    // Returns the port to connect to
    quint16 startRelay(quint16 proxyPort)
    {
        ProxyServer proxy;
        proxy.type = ProxyTypeSocks5;
        proxy.id = 1;
        proxy.port = proxyPort;
        proxy.addresses = { QHostAddress::LocalHost };

        m_relay.setProxies({ proxy });

        if (!m_relay.listen(/*isIPv6=*/false, /*isUdp=*/false))
            return 0;

        const std::vector<DWORD> idsBefore = processThreadIds();

        if (!m_relay.start())
            return 0;

        const std::vector<DWORD> idsAfter = processThreadIds();

        std::vector<DWORD> newIds;
        std::set_difference(idsAfter.begin(), idsAfter.end(), idsBefore.begin(), idsBefore.end(),
                std::back_inserter(newIds));

        if (newIds.size() == 1) {
            m_relayThread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, newIds.front());
        }

        return m_relay.listenPort(/*isIPv6=*/false, /*isUdp=*/false);
    }

    bool connectClients(quint16 port, int count)
    {
        for (int i = 0; i < count; ++i) {
            const SOCKET socket = TestSocket::connectTo(port);
            if (socket == INVALID_SOCKET)
                return false;

            // No receive timeout: a slow transfer isn't a hang
            DWORD noTimeout = 0;
            setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&noTimeout),
                    sizeof(noTimeout));

            m_clients.push_back(socket);
        }

        return true;
    }

    // Each client sends its bytes, half-closes and receives the echo till its end
    void runThroughput(const char *name, qint64 bytesPerConn)
    {
        const QByteArray chunk(benchChunkSize, 'x');

        std::vector<qint64> received(m_clients.size());
        std::vector<std::thread> threads;

        const double relayCpu0 = threadCpuSecs(m_relayThread);
        const double procCpu0 = processCpuSecs();

        QElapsedTimer timer;
        timer.start();

        for (size_t i = 0; i < m_clients.size(); ++i) {
            const SOCKET socket = m_clients[i];

            threads.emplace_back([&, socket] {
                qint64 left = bytesPerConn;
                while (left > 0) {
                    const int size = int(qMin<qint64>(left, chunk.size()));
                    if (!TestSocket::sendAll(socket, chunk.left(size)))
                        break;
                    left -= size;
                }
                shutdown(socket, SD_SEND);
            });

            threads.emplace_back([&, i, socket] {
                std::unique_ptr<char[]> buf(new char[benchChunkSize]);
                qint64 total = 0;
                for (;;) {
                    const int n = recv(socket, buf.get(), benchChunkSize, 0);
                    if (n <= 0)
                        break;
                    total += n;
                }
                received[i] = total;
            });
        }

        for (std::thread &thread : threads) {
            thread.join();
        }

        const double secs = double(timer.nsecsElapsed()) / 1e9;
        const double relayCpu = threadCpuSecs(m_relayThread) - relayCpu0;
        const double procCpu = processCpuSecs() - procCpu0;

        for (qint64 total : received) {
            ASSERT_EQ(total, bytesPerConn);
        }

        const double mb = double(bytesPerConn) * double(m_clients.size()) / (1024 * 1024);

        printf("BENCH test=%s conns=%d mb=%.0f secs=%.3f mbps=%.1f relayCpu=%.3f procCpu=%.3f\n",
                name, int(m_clients.size()), mb, secs, mb / secs, relayCpu, procCpu);
        fflush(stdout);
    }

    enum Route : qint8 {
        RouteDirect = 0,
        RouteRelay,
        RouteRelayFakeProxy,
    };

    void runThroughputTest(const char *name, Route route, int defaultConns, int defaultMbPerConn)
    {
        const bool viaRelay = (route != RouteDirect);

        const int conns = envInt("BENCH_CONNS", defaultConns);
        const qint64 bytesPerConn = qint64(envInt("BENCH_MB", defaultMbPerConn)) * 1024 * 1024;

        BenchProxy benchProxy(/*socks=*/viaRelay, /*idle=*/false);
        FakeProxy oneFakeProxy({});

        quint16 proxyPort;
        if (route == RouteRelayFakeProxy) {
            ASSERT_TRUE(oneFakeProxy.start());
            proxyPort = oneFakeProxy.port();
        } else {
            ASSERT_TRUE(benchProxy.start());
            proxyPort = benchProxy.port();
        }

        const quint16 port = viaRelay ? startRelay(proxyPort) : proxyPort;
        ASSERT_NE(port, 0);

        ASSERT_TRUE(connectClients(port, conns));

        runThroughput(name, bytesPerConn);

        for (SOCKET &socket : m_clients) {
            ProxyRelayUtil::closeSocket(socket);
        }
        m_clients.clear();
    }

    void runIdleTest(const char *name, bool viaRelay)
    {
        const int conns = envInt("BENCH_IDLE_CONNS", 1000);

        BenchProxy benchProxy(/*socks=*/viaRelay, /*idle=*/true);
        ASSERT_TRUE(benchProxy.start());

        const quint16 port = viaRelay ? startRelay(benchProxy.port()) : benchProxy.port();
        ASSERT_NE(port, 0);

        m_clients.reserve(conns);

        const MemInfo before = memInfo();

        for (int i = 0; i < conns; ++i) {
            ASSERT_TRUE(connectClients(port, 1));

            const SOCKET socket = m_clients.back();
            ASSERT_TRUE(TestSocket::sendAll(socket, "ping"));
            ASSERT_EQ(TestSocket::recvExact(socket, 4), "ping");
        }

        const MemInfo after = memInfo();

        const qint64 privateDelta = after.privateUsage - before.privateUsage;
        const qint64 wsDelta = after.workingSet - before.workingSet;

        printf("BENCH test=%s conns=%d privateKb=%.0f privatePerConnKb=%.2f wsPerConnKb=%.2f\n",
                name, conns, double(privateDelta) / 1024, double(privateDelta) / 1024 / conns,
                double(wsDelta) / 1024 / conns);
        fflush(stdout);

        for (SOCKET &socket : m_clients) {
            ProxyRelayUtil::closeSocket(socket);
        }
        m_clients.clear();
    }

protected:
    HANDLE m_relayThread = nullptr;

    std::vector<SOCKET> m_clients;

    BenchRelay m_relay;
};

TEST_F(ProxyBenchTest, DISABLED_directOne)
{
    runThroughputTest("directOne", RouteDirect, 1, 1024);
}

TEST_F(ProxyBenchTest, DISABLED_directMany)
{
    runThroughputTest("directMany", RouteDirect, 100, 10);
}

TEST_F(ProxyBenchTest, DISABLED_fakeProxyOne)
{
    runThroughputTest("fakeProxyOne", RouteRelayFakeProxy, 1, 1024);
}

TEST_F(ProxyBenchTest, DISABLED_relayOne)
{
    runThroughputTest("relayOne", RouteRelay, 1, 1024);
}

TEST_F(ProxyBenchTest, DISABLED_relayMany)
{
    runThroughputTest("relayMany", RouteRelay, 100, 10);
}

TEST_F(ProxyBenchTest, DISABLED_directIdle)
{
    runIdleTest("directIdle", /*viaRelay=*/false);
}

TEST_F(ProxyBenchTest, DISABLED_relayIdle)
{
    runIdleTest("relayIdle", /*viaRelay=*/true);
}
