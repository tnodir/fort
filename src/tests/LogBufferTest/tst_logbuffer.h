#pragma once

#include <QSignalSpy>

#include <iterator>

#include <googletest.h>

#include <driver/drivercommon.h>
#include <log/logbuffer.h>
#include <log/logentryapp.h>
#include <log/logentryconn.h>
#include <log/logentryflowclosed.h>
#include <log/logentryflowtraf.h>
#include <log/logentrypendingdecided.h>
#include <log/logentryprocexit.h>
#include <log/logentryprocnew.h>
#include <log/logentryprocsign.h>
#include <log/logentryprocstart.h>
#include <log/logentrytime.h>
#include <util/dateutil.h>

namespace {

inline constexpr QStringView childPath = u"C:\\ch.exe";
inline constexpr QStringView parentPath = u"C:\\parent.exe";

ip_addr_t makeIp6(int v)
{
    ip_addr_t ip;
    ip.v6.addr32[0] = v;
    ip.v6.addr32[1] = v + 1;
    ip.v6.addr32[2] = v + 2;
    ip.v6.addr32[3] = v + 3;
    return ip;
}

int compareIp6(ip_addr_t lhs, ip_addr_t rhs)
{
    return memcmp(lhs.v6.data, rhs.v6.data, sizeof(ip6_addr_t));
}

struct ConnFlag
{
    bool (*get)(const LogEntryConn &entry);
    void (*set)(LogEntryConn &entry, bool v);
};

inline constexpr ConnFlag connFlags[] = {
    { [](const LogEntryConn &e) { return e.blocked(); },
            [](LogEntryConn &e, bool v) { e.setBlocked(v); } },
    { [](const LogEntryConn &e) { return e.alerted(); },
            [](LogEntryConn &e, bool v) { e.setAlerted(v); } },
    { [](const LogEntryConn &e) { return e.dropped(); },
            [](LogEntryConn &e, bool v) { e.setDropped(v); } },
    { [](const LogEntryConn &e) { return e.terminated(); },
            [](LogEntryConn &e, bool v) { e.setTerminated(v); } },
    { [](const LogEntryConn &e) { return e.inbound(); },
            [](LogEntryConn &e, bool v) { e.setInbound(v); } },
    { [](const LogEntryConn &e) { return e.loopback(); },
            [](LogEntryConn &e, bool v) { e.setLoopback(v); } },
    { [](const LogEntryConn &e) { return e.localNet(); },
            [](LogEntryConn &e, bool v) { e.setLocalNet(v); } },
    { [](const LogEntryConn &e) { return e.injected(); },
            [](LogEntryConn &e, bool v) { e.setInjected(v); } },
    { [](const LogEntryConn &e) { return e.proxied(); },
            [](LogEntryConn &e, bool v) { e.setProxied(v); } },
    { [](const LogEntryConn &e) { return e.proxyRelay(); },
            [](LogEntryConn &e, bool v) { e.setProxyRelay(v); } },
    { [](const LogEntryConn &e) { return e.appAsked(); },
            [](LogEntryConn &e, bool v) { e.setAppAsked(v); } },
    { [](const LogEntryConn &e) { return e.appAlerted(); },
            [](LogEntryConn &e, bool v) { e.setAppAlerted(v); } },
    { [](const LogEntryConn &e) { return e.procLogged(); },
            [](LogEntryConn &e, bool v) { e.setProcLogged(v); } },
    { [](const LogEntryConn &e) { return e.flowLogging(); },
            [](LogEntryConn &e, bool v) { e.setFlowLogging(v); } },
    { [](const LogEntryConn &e) { return e.activityOnly(); },
            [](LogEntryConn &e, bool v) { e.setActivityOnly(v); } },
};

inline constexpr int connFlagsCount = int(std::size(connFlags));

// Each flag is a bit of its own: none of them, each one alone and all of them
inline constexpr int connFlagsTestCount = connFlagsCount + 2;

quint32 connFlagsMask(int testIndex)
{
    if (testIndex == 0)
        return 0;

    if (testIndex > connFlagsCount)
        return (1u << connFlagsCount) - 1;

    return 1u << (testIndex - 1);
}

void setConnFlags(LogEntryConn &entry, quint32 mask)
{
    for (int i = 0; i < connFlagsCount; ++i) {
        connFlags[i].set(entry, (mask & (1u << i)) != 0);
    }
}

void checkConnFlags(const LogEntryConn &entry, quint32 mask)
{
    for (int i = 0; i < connFlagsCount; ++i) {
        EXPECT_EQ(connFlags[i].get(entry), (mask & (1u << i)) != 0) << "flag #" << i;
    }
}

}

class LogBufferTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void LogBufferTest::SetUp() { }

void LogBufferTest::TearDown() { }

TEST_F(LogBufferTest, blockedWriteRead)
{
    const QString path("C:\\test\\");

    const int pathSize = path.size();
    ASSERT_EQ(pathSize, 8);

    const int entrySize = DriverCommon::logAppHeaderSize() + pathSize * sizeof(wchar_t);

    const int testCount = 3;

    LogBuffer buf(entrySize * testCount);

    const quint32 pid = 1;
    LogEntryApp entry(pid, path);

    // Write
    for (int i = 0; i < testCount; ++i) {
        buf.writeEntryApp(&entry);
    }

    // Read
    int readCount = 0;
    while (buf.peekEntryType() == FORT_LOG_TYPE_APP) {
        buf.readEntryApp(&entry);

        ASSERT_EQ(entry.type(), FORT_LOG_TYPE_APP);
        ASSERT_EQ(entry.pid(), pid);
        ASSERT_EQ(entry.kernelPath(), path);

        ++readCount;
    }
    ASSERT_EQ(readCount, testCount);
}

TEST_F(LogBufferTest, blockedIp4WriteRead)
{
    const QString path("C:\\test\\");

    const int pathSize = path.size();
    ASSERT_EQ(pathSize, 8);

    const int entrySize = DriverCommon::logConnHeaderSize() + pathSize * sizeof(wchar_t);

    const int testCount = connFlagsTestCount;

    LogBuffer buf(entrySize * testCount);

    LogEntryConn entry;
    entry.setKernelPath(path);

    // Write
    for (int i = 0; i < testCount; ++i) {
        int v = i;
        setConnFlags(entry, connFlagsMask(v));
        entry.setReason(++v);
        entry.setIpProto(++v);
        entry.setProxyId(++v);
        entry.setLocalPort(++v);
        entry.setRemotePort(++v);
        entry.setCountry(++v);
        entry.setLocalIp4(++v);
        entry.setRemoteIp4(++v);
        entry.setPid(++v);
        entry.setFlowId((quint64(++v) << 32) | 0xF0000000u);

        buf.writeEntryConn(&entry);
    }

    // Read
    int index = 0;
    while (buf.peekEntryType() == FORT_LOG_TYPE_CONN) {
        buf.readEntryConn(&entry);

        int v = index++;
        ASSERT_EQ(entry.type(), FORT_LOG_TYPE_CONN);
        ASSERT_FALSE(entry.isIPv6());
        checkConnFlags(entry, connFlagsMask(v));
        ASSERT_EQ(entry.reason(), ++v);
        ASSERT_EQ(entry.ipProto(), ++v);
        ASSERT_EQ(entry.proxyId(), ++v);
        ASSERT_EQ(entry.localPort(), ++v);
        ASSERT_EQ(entry.remotePort(), ++v);
        ASSERT_EQ(entry.country(), ++v);
        ASSERT_EQ(entry.localIp4(), ++v);
        ASSERT_EQ(entry.remoteIp4(), ++v);
        ASSERT_EQ(entry.pid(), ++v);
        ASSERT_EQ(entry.flowId(), (quint64(++v) << 32) | 0xF0000000u);
        ASSERT_EQ(entry.kernelPath(), path);
    }
    ASSERT_EQ(index, testCount);
}

TEST_F(LogBufferTest, blockedIp6WriteRead)
{
    const QString path("C:\\test6\\");

    const int pathSize = path.size();
    ASSERT_EQ(pathSize, 9);

    constexpr bool isIPv6 = true;
    const int entrySize = DriverCommon::logConnHeaderSize(isIPv6) + pathSize * sizeof(wchar_t);

    const int testCount = connFlagsTestCount;

    LogBuffer buf(entrySize * testCount);

    LogEntryConn entry;
    entry.setIsIPv6(isIPv6);
    entry.setKernelPath(path);

    // Write
    for (int i = 0; i < testCount; ++i) {
        int v = i;
        setConnFlags(entry, connFlagsMask(v));
        entry.setReason(++v);
        entry.setIpProto(++v);
        entry.setProxyId(++v);
        entry.setLocalPort(++v);
        entry.setRemotePort(++v);
        entry.setCountry(++v);
        entry.setLocalIp(makeIp6(++v));
        entry.setRemoteIp(makeIp6(++v));
        entry.setPid(++v);

        buf.writeEntryConn(&entry);
    }

    // Read
    int index = 0;
    while (buf.peekEntryType() == FORT_LOG_TYPE_CONN) {
        buf.readEntryConn(&entry);

        int v = index++;
        ASSERT_EQ(entry.type(), FORT_LOG_TYPE_CONN);
        ASSERT_TRUE(entry.isIPv6());
        checkConnFlags(entry, connFlagsMask(v));
        ASSERT_EQ(entry.reason(), ++v);
        ASSERT_EQ(entry.ipProto(), ++v);
        ASSERT_EQ(entry.proxyId(), ++v);
        ASSERT_EQ(entry.localPort(), ++v);
        ASSERT_EQ(entry.remotePort(), ++v);
        ASSERT_EQ(entry.country(), ++v);
        ASSERT_EQ(compareIp6(entry.localIp(), makeIp6(++v)), 0);
        ASSERT_EQ(compareIp6(entry.remoteIp(), makeIp6(++v)), 0);
        ASSERT_EQ(entry.pid(), ++v);
        ASSERT_EQ(entry.kernelPath(), path);
    }
    ASSERT_EQ(index, testCount);
}

TEST_F(LogBufferTest, inheritedConnWriteRead)
{
    const QString path = childPath.toString();
    const QString inheritPath = parentPath.toString();

    const int pathLen = path.size() * int(sizeof(wchar_t));
    const int inheritPathLen = inheritPath.size() * int(sizeof(wchar_t));
    ASSERT_EQ(pathLen % 4, 2); // the inherited path is aligned after it

    const int entrySize = DriverCommon::logConnSize(pathLen, inheritPathLen);
    ASSERT_EQ(entrySize, DriverCommon::logConnHeaderSize() + (pathLen + 2) + (inheritPathLen + 2));

    const int testCount = 4;

    LogBuffer buf(entrySize * testCount);

    LogEntryConn entry;
    entry.setKernelPath(path);

    // Write
    for (int i = 0; i < testCount; ++i) {
        const bool inherited = (i & 1) != 0;
        entry.setInherited(inherited);
        entry.setInheritKernelPath(inherited ? inheritPath : QString());
        entry.setPid(i + 1);

        buf.writeEntryConn(&entry);
    }

    // Read
    int index = 0;
    while (buf.peekEntryType() == FORT_LOG_TYPE_CONN) {
        buf.readEntryConn(&entry);

        const bool inherited = (index & 1) != 0;
        ASSERT_EQ(entry.inherited(), inherited);
        ASSERT_EQ(entry.inheritKernelPath(), inherited ? inheritPath : QString());
        ASSERT_EQ(entry.pid(), ++index);
        ASSERT_EQ(entry.kernelPath(), path);
    }
    ASSERT_EQ(index, testCount);
    ASSERT_EQ(buf.offset(), buf.top());
}

TEST_F(LogBufferTest, timeWriteRead)
{
    const int entrySize = DriverCommon::logTimeSize();

    LogBuffer buf(entrySize);

    const qint64 unixTime = DateUtil::getUnixTime();
    LogEntryTime entry(unixTime);

    // Write
    buf.writeEntryTime(&entry);

    // Read
    ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_TIME);
    buf.readEntryTime(&entry);
    ASSERT_EQ(entry.unixTime(), unixTime);
}

TEST_F(LogBufferTest, flowTrafWriteRead)
{
    const int flowCount = 3;

    QByteArray flowsData(flowCount * DriverCommon::logFlowStatSize(), Qt::Uninitialized);
    char *output = flowsData.data();

    for (int i = 0; i < flowCount; ++i) {
        FORT_FLOW_STAT flowStat = { .flow_id = 0x89ABCDEF01234567ull + i };
        flowStat.traf.in_bytes = 0x12345678u + i;
        flowStat.traf.out_bytes = 0x87654321u + i;

        output = DriverCommon::logFlowStatWrite(output, flowStat);
    }
    ASSERT_EQ(output, flowsData.constData() + flowsData.size());

    LogBuffer buf(DriverCommon::logFlowTrafSize(flowCount) + DriverCommon::logTimeSize());

    // Write: the next record follows the flows
    const LogEntryFlowTraf flowTrafEntry(flowCount, flowsData.constData());
    buf.writeEntryFlowTraf(&flowTrafEntry);

    LogEntryTime timeEntry(DateUtil::getUnixTime());
    buf.writeEntryTime(&timeEntry);

    // Read
    ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_FLOW_TRAF);
    LogEntryFlowTraf readEntry;
    buf.readEntryFlowTraf(&readEntry);
    ASSERT_EQ(readEntry.flowCount(), flowCount);

    for (int i = 0; i < flowCount; ++i) {
        const FORT_FLOW_STAT flowStat = readEntry.flowStat(i);
        ASSERT_EQ(flowStat.flow_id, 0x89ABCDEF01234567ull + i);
        ASSERT_EQ(flowStat.traf.in_bytes, 0x12345678u + i);
        ASSERT_EQ(flowStat.traf.out_bytes, 0x87654321u + i);
    }

    ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_TIME);
    buf.readEntryTime(&timeEntry);

    ASSERT_EQ(buf.offset(), buf.top());
}

TEST_F(LogBufferTest, flowClosedWriteRead)
{
    const QString path("C:\\test\\");

    const int connSize = int(DriverCommon::logConnHeaderSize() + path.size() * sizeof(wchar_t));
    const int flowClosedSize = DriverCommon::logFlowClosedSize();

    const int testCount = 3;

    LogBuffer buf((connSize + flowClosedSize) * testCount);

    LogEntryConn connEntry;
    connEntry.setKernelPath(path);

    // Write: the records of different sizes alternate
    for (int i = 0; i < testCount; ++i) {
        connEntry.setPid(i + 1);
        buf.writeEntryConn(&connEntry);

        LogEntryFlowClosed flowClosedEntry(0x89ABCDEF01234567ull + i);
        flowClosedEntry.setInBytes(0x12345678u + i);
        flowClosedEntry.setOutBytes(0x87654321u + i);
        buf.writeEntryFlowClosed(&flowClosedEntry);
    }

    // Read
    for (int i = 0; i < testCount; ++i) {
        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_CONN);
        buf.readEntryConn(&connEntry);
        ASSERT_EQ(connEntry.pid(), i + 1);
        ASSERT_EQ(connEntry.kernelPath(), path);

        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_FLOW_CLOSED);
        LogEntryFlowClosed flowClosedEntry;
        buf.readEntryFlowClosed(&flowClosedEntry);
        ASSERT_EQ(flowClosedEntry.flowId(), 0x89ABCDEF01234567ull + i);
        ASSERT_EQ(flowClosedEntry.inBytes(), 0x12345678u + i);
        ASSERT_EQ(flowClosedEntry.outBytes(), 0x87654321u + i);
    }

    ASSERT_EQ(buf.offset(), buf.top());
}

TEST_F(LogBufferTest, pendingDecidedWriteRead)
{
    const QString path("C:\\test\\");

    const int connSize = int(DriverCommon::logConnHeaderSize() + path.size() * sizeof(wchar_t));
    const int pendingDecidedSize = DriverCommon::logPendingDecidedSize();

    const int testCount = 3;

    LogBuffer buf((connSize + pendingDecidedSize) * testCount);

    LogEntryConn connEntry;
    connEntry.setKernelPath(path);

    // Write: the pending connection, then its decision
    for (int i = 0; i < testCount; ++i) {
        connEntry.setPid(i + 1);
        buf.writeEntryConn(&connEntry);

        const LogEntryPendingDecided pendingDecidedEntry(0x89ABCDEF01234567ull + i);
        buf.writeEntryPendingDecided(&pendingDecidedEntry);
    }

    // Read
    for (int i = 0; i < testCount; ++i) {
        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_CONN);
        buf.readEntryConn(&connEntry);
        ASSERT_EQ(connEntry.pid(), i + 1);

        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_PENDING_DECIDED);
        LogEntryPendingDecided pendingDecidedEntry;
        buf.readEntryPendingDecided(&pendingDecidedEntry);
        ASSERT_EQ(pendingDecidedEntry.flowId(), 0x89ABCDEF01234567ull + i);
    }

    ASSERT_EQ(buf.offset(), buf.top());
}

namespace {

// The inherited process's name of every second record, of different sizes
QString procNewInheritPath(int i)
{
    return (i % 2 != 0) ? parentPath.left(parentPath.size() - i).toString() : QString();
}

}

TEST_F(LogBufferTest, procNewSize)
{
    const QString path = childPath.toString();
    const QString inheritPath = parentPath.toString();

    const int pathLen = path.size() * int(sizeof(wchar_t));
    const int inheritPathLen = inheritPath.size() * int(sizeof(wchar_t));
    ASSERT_EQ(pathLen % 4, 2); // the inherited path is aligned after it

    ASSERT_EQ(DriverCommon::logProcNewInheritPathOffset(pathLen),
            DriverCommon::logProcNewHeaderSize() + (pathLen + 2));
    ASSERT_EQ(DriverCommon::logProcNewSize(pathLen, inheritPathLen),
            DriverCommon::logProcNewHeaderSize() + (pathLen + 2) + (inheritPathLen + 2));
}

TEST_F(LogBufferTest, procNewWriteRead)
{
    const QString path("C:\\test\\app.exe");

    const int testCount = 3;

    LogBuffer buf;

    // Write: the App and the Process New records of different sizes alternate
    for (int i = 0; i < testCount; ++i) {
        LogEntryApp appEntry(i + 1, path.left(path.size() - i));
        appEntry.setBlocked(i % 2 != 0);
        appEntry.setAlerted(i % 2 == 0);
        buf.writeEntryApp(&appEntry);

        LogEntryProcNew procNewEntry(i + 11, path.left(i + 1));
        procNewEntry.setAppId(i + 21);
        procNewEntry.setInheritKernelPath(procNewInheritPath(i));
        buf.writeEntryProcNew(&procNewEntry);
    }

    // Read
    for (int i = 0; i < testCount; ++i) {
        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_APP);
        LogEntryApp appEntry;
        buf.readEntryApp(&appEntry);
        ASSERT_EQ(appEntry.pid(), i + 1);
        ASSERT_EQ(appEntry.blocked(), i % 2 != 0);
        ASSERT_EQ(appEntry.alerted(), i % 2 == 0);
        ASSERT_EQ(appEntry.kernelPath(), path.left(path.size() - i));

        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_PROC_NEW);
        LogEntryProcNew procNewEntry;
        buf.readEntryProcNew(&procNewEntry);
        ASSERT_EQ(procNewEntry.pid(), i + 11);
        ASSERT_EQ(procNewEntry.appId(), i + 21);
        ASSERT_EQ(procNewEntry.kernelPath(), path.left(i + 1));
        ASSERT_EQ(procNewEntry.inheritKernelPath(), procNewInheritPath(i));
    }

    ASSERT_EQ(buf.offset(), buf.top());
}

TEST_F(LogBufferTest, procStartExitWriteRead)
{
    const QString path("C:\\test\\app.exe");

    const int testCount = 3;

    LogBuffer buf;

    // Write: the Process Start records of different sizes and the Process Exit ones alternate
    for (int i = 0; i < testCount; ++i) {
        LogEntryProcStart procStartEntry(i + 11, path.left(path.size() - i));
        procStartEntry.setParentPid(i + 31);
        procStartEntry.setCreateTime(0x123456789LL + i);
        buf.writeEntryProcStart(&procStartEntry);

        const LogEntryProcExit procExitEntry(i + 41);
        buf.writeEntryProcPid(&procExitEntry);
    }

    // Read
    for (int i = 0; i < testCount; ++i) {
        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_PROC_START);
        LogEntryProcStart procStartEntry;
        buf.readEntryProcStart(&procStartEntry);
        ASSERT_EQ(procStartEntry.pid(), i + 11);
        ASSERT_EQ(procStartEntry.parentPid(), i + 31);
        ASSERT_EQ(procStartEntry.createTime(), 0x123456789LL + i);
        ASSERT_EQ(procStartEntry.kernelPath(), path.left(path.size() - i));

        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_PROC_EXIT);
        LogEntryProcExit procExitEntry;
        buf.readEntryProcPid(&procExitEntry);
        ASSERT_EQ(procExitEntry.pid(), i + 41);
    }

    ASSERT_EQ(buf.offset(), buf.top());
}

TEST_F(LogBufferTest, procSignWriteRead)
{
    const QString path("C:\\test\\app.exe");

    const int testCount = 3;

    LogBuffer buf;

    // Write: the Process Sign records of different sizes
    for (int i = 0; i < testCount; ++i) {
        LogEntryProcSign procSignEntry(i + 11, path.left(path.size() - i));
        procSignEntry.setInherited(i == 2);
        procSignEntry.setAppId(0x23456789U + i);
        procSignEntry.setCreateTime(0x123456789LL + i);
        procSignEntry.setWritable(i == 1);
        procSignEntry.setVolumeSerial(0x89ABCDEF + i);
        procSignEntry.setFileId(0x123456789ABCDEFULL + i);
        procSignEntry.setUsn(0x2345678901LL + i);
        buf.writeEntryProcSign(&procSignEntry);
    }

    // Read
    for (int i = 0; i < testCount; ++i) {
        ASSERT_EQ(buf.peekEntryType(), FORT_LOG_TYPE_PROC_SIGN);
        LogEntryProcSign procSignEntry;
        buf.readEntryProcSign(&procSignEntry);
        ASSERT_EQ(procSignEntry.pid(), i + 11);
        ASSERT_EQ(procSignEntry.inherited(), i == 2);
        ASSERT_EQ(procSignEntry.appId(), 0x23456789U + i);
        ASSERT_EQ(procSignEntry.createTime(), 0x123456789LL + i);
        ASSERT_EQ(procSignEntry.writable(), i == 1);
        ASSERT_EQ(procSignEntry.volumeSerial(), 0x89ABCDEF + i);
        ASSERT_EQ(procSignEntry.fileId(), 0x123456789ABCDEFULL + i);
        ASSERT_EQ(procSignEntry.usn(), 0x2345678901LL + i);
        ASSERT_EQ(procSignEntry.kernelPath(), path.left(path.size() - i));
    }

    ASSERT_EQ(buf.offset(), buf.top());
}
