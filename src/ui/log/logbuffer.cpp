#include "logbuffer.h"

#include <driver/drivercommon.h>

#include "logentryapp.h"
#include "logentryconn.h"
#include "logentryflowclosed.h"
#include "logentryflowtraf.h"
#include "logentrypendingdecided.h"
#include "logentryprocnew.h"
#include "logentryprocsign.h"
#include "logentryprocstart.h"
#include "logentrystattraf.h"
#include "logentrytime.h"

namespace {

quint16 pathSize(const QString &path)
{
    return quint16(path.size()) * sizeof(wchar_t);
}

FORT_LOG_PROC_HEADER procHeader(const LogEntryProcPath *logEntry, quint16 pathLen)
{
    return {
        .path_len = pathLen,
        .process_id = logEntry->pid(),
    };
}

void setProcEntry(
        LogEntryProcPath *logEntry, const FORT_LOG_PROC_HEADER &header, const QString &kernelPath)
{
    logEntry->setPid(header.process_id);
    logEntry->setKernelPath(kernelPath);
}

void writePath(char *output, const QString &path)
{
    path.toWCharArray((wchar_t *) output);
}

QString readPath(const char *input, quint16 pathLen)
{
    if (pathLen == 0)
        return {};

    return QString::fromWCharArray((const wchar_t *) input, pathLen / int(sizeof(wchar_t)));
}

}

LogBuffer::LogBuffer(int bufferSize, QObject *parent) :
    QObject(parent),
    m_array(bufferSize ? bufferSize : DriverCommon::bufferSize(), Qt::Initialization::Uninitialized)
{
}

void LogBuffer::reset(int top)
{
    m_top = top;
    m_offset = 0;
}

char *LogBuffer::output()
{
    return m_array.data() + m_top;
}

const char *LogBuffer::input() const
{
    return m_array.constData() + m_offset;
}

void LogBuffer::prepareFor(int len)
{
    const int newSize = m_top + len;

    if (newSize > m_array.size()) {
        m_array.resize(newSize);
    }
}

char *LogBuffer::appendEntry(quint32 entrySize)
{
    prepareFor(int(entrySize));

    char *output = this->output();

    m_top += int(entrySize);

    return output;
}

const char *LogBuffer::entryInput() const
{
    Q_ASSERT(m_offset < m_top);

    return input();
}

void LogBuffer::skipEntry(quint32 entrySize)
{
    m_offset += int(entrySize);
}

const char *LogBuffer::takeEntry(quint32 entrySize)
{
    const char *input = entryInput();

    skipEntry(entrySize);

    return input;
}

FortLogType LogBuffer::peekEntryType()
{
    if (m_offset >= m_top)
        return FORT_LOG_TYPE_NONE;

    const char *input = this->input();

    const auto type = DriverCommon::logType(input);

    return static_cast<FortLogType>(type);
}

void LogBuffer::writeEntryApp(const LogEntryApp *logEntry)
{
    const QString path = logEntry->kernelPath();
    const quint16 pathLen = pathSize(path);

    char *output = appendEntry(DriverCommon::logAppSize(pathLen));

    const DriverCommon::LogAppHeader header = {
        .blocked = logEntry->blocked(),
        .alerted = logEntry->alerted(),
        .pathLen = pathLen,
        .pid = logEntry->pid(),
    };

    DriverCommon::logAppHeaderWrite(output, header);
    writePath(output + DriverCommon::logAppHeaderSize(), path);
}

void LogBuffer::readEntryApp(LogEntryApp *logEntry)
{
    const char *input = entryInput();

    const auto header = DriverCommon::logAppHeaderRead(input);

    logEntry->setBlocked(header.blocked);
    logEntry->setAlerted(header.alerted);
    logEntry->setPid(header.pid);
    logEntry->setKernelPath(readPath(input + DriverCommon::logAppHeaderSize(), header.pathLen));

    skipEntry(DriverCommon::logAppSize(header.pathLen));
}

void LogBuffer::writeEntryConn(const LogEntryConn *logEntry)
{
    const QString path = logEntry->kernelPath();
    const quint16 pathLen = pathSize(path);

    const QString inheritPath = logEntry->inheritKernelPath();
    const quint16 inheritPathLen = pathSize(inheritPath);

    const bool isIPv6 = logEntry->isIPv6();

    char *output = appendEntry(DriverCommon::logConnSize(pathLen, inheritPathLen, isIPv6));

    const FORT_CONF_META_CONN conn = {
        .inbound = logEntry->inbound(),
        .isIPv6 = logEntry->isIPv6(),
        .is_loopback = logEntry->loopback(),
        .is_local_net = logEntry->localNet(),
        .inherited = logEntry->inherited(),
        .injected = logEntry->injected(),
        .app_asked = logEntry->appAsked(),
        .proc_logged = logEntry->procLogged(),
        .flow_logging = logEntry->flowLogging(),
        .activity_only = logEntry->activityOnly(),
        .act = {
            .blocked = logEntry->blocked(),
            .drop_blocked = logEntry->dropped(),
            .conn_alert = logEntry->alerted(),
            .terminated = logEntry->terminated(),
            .zone_id = logEntry->zoneId(),
        },
        .reason = logEntry->reason(),
        .ip_proto = logEntry->ipProto(),
        .rule_id = logEntry->ruleId(),
        .local_port = logEntry->localPort(),
        .remote_port = logEntry->remotePort(),
        .country = logEntry->country(),
        .process_id = logEntry->pid(),
        .flow_id = logEntry->flowId(),
        .local_ip = logEntry->localIp(),
        .remote_ip = logEntry->remoteIp(),
        .app = {
            .data = {
                .app_id = logEntry->appId(),
            },
        },
    };

    DriverCommon::logConnHeaderWrite(output, &conn, pathLen, inheritPathLen);

    writePath(output + DriverCommon::logConnHeaderSize(isIPv6), path);
    writePath(output + DriverCommon::logConnInheritPathOffset(pathLen, isIPv6), inheritPath);
}

void LogBuffer::readEntryConn(LogEntryConn *logEntry)
{
    const char *input = entryInput();

    FORT_CONF_META_CONN conn;
    quint16 pathLen;
    quint16 inheritPathLen;

    DriverCommon::logConnHeaderRead(input, &conn, &pathLen, &inheritPathLen);

    const QString path = readPath(input + DriverCommon::logConnHeaderSize(conn.isIPv6), pathLen);
    const QString inheritPath = readPath(
            input + DriverCommon::logConnInheritPathOffset(pathLen, conn.isIPv6), inheritPathLen);

    logEntry->setBlocked(conn.act.blocked);
    logEntry->setDropped(conn.act.drop_blocked);
    logEntry->setAlerted(conn.act.conn_alert);
    logEntry->setTerminated(conn.act.terminated);
    logEntry->setIsIPv6(conn.isIPv6);
    logEntry->setInbound(conn.inbound);
    logEntry->setLoopback(conn.is_loopback);
    logEntry->setLocalNet(conn.is_local_net);
    logEntry->setInherited(conn.inherited);
    logEntry->setInjected(conn.injected);
    logEntry->setAppAsked(conn.app_asked);
    logEntry->setProcLogged(conn.proc_logged);
    logEntry->setFlowLogging(conn.flow_logging);
    logEntry->setActivityOnly(conn.activity_only);
    logEntry->setInheritKernelPath(inheritPath);
    logEntry->setReason(conn.reason);
    logEntry->setIpProto(conn.ip_proto);
    logEntry->setZoneId(conn.act.zone_id);
    logEntry->setRuleId(conn.rule_id);
    logEntry->setLocalPort(conn.local_port);
    logEntry->setRemotePort(conn.remote_port);
    logEntry->setCountry(conn.country);
    logEntry->setLocalIp(conn.local_ip);
    logEntry->setRemoteIp(conn.remote_ip);
    logEntry->setAppId(conn.app.data.app_id);
    logEntry->setPid(conn.process_id);
    logEntry->setFlowId(conn.flow_id);
    logEntry->setKernelPath(path);

    skipEntry(DriverCommon::logConnSize(pathLen, inheritPathLen, conn.isIPv6));
}

void LogBuffer::writeEntryProcStart(const LogEntryProcStart *logEntry)
{
    const QString path = logEntry->kernelPath();
    const quint16 pathLen = pathSize(path);

    char *output = appendEntry(DriverCommon::logProcStartSize(pathLen));

    const FORT_LOG_PROC_START_HEADER header = {
        .parent_process_id = logEntry->parentPid(),
        .create_time = logEntry->createTime(),
        .proc = procHeader(logEntry, pathLen),
    };

    DriverCommon::logProcStartHeaderWrite(output, header);

    writePath(output + DriverCommon::logProcStartHeaderSize(), path);
}

void LogBuffer::readEntryProcStart(LogEntryProcStart *logEntry)
{
    const char *input = entryInput();

    const auto header = DriverCommon::logProcStartHeaderRead(input);

    const quint16 pathLen = header.proc.path_len;

    const QString path = readPath(input + DriverCommon::logProcStartHeaderSize(), pathLen);

    setProcEntry(logEntry, header.proc, path);
    logEntry->setParentPid(header.parent_process_id);
    logEntry->setCreateTime(header.create_time);

    skipEntry(DriverCommon::logProcStartSize(pathLen));
}

void LogBuffer::writeEntryProcSign(const LogEntryProcSign *logEntry)
{
    const QString path = logEntry->kernelPath();
    const quint16 pathLen = pathSize(path);

    char *output = appendEntry(DriverCommon::logProcSignSize(pathLen));

    const FORT_LOG_PROC_SIGN_HEADER header = {
        .create_time = logEntry->createTime(),
        .proc = procHeader(logEntry, pathLen),
        .file = {
            .writable = logEntry->writable(),
            .volume_serial = logEntry->volumeSerial(),
            .file_id = logEntry->fileId(),
            .usn = logEntry->usn(),
        },
    };

    DriverCommon::logProcSignHeaderWrite(output, header);

    writePath(output + DriverCommon::logProcSignHeaderSize(), path);
}

void LogBuffer::readEntryProcSign(LogEntryProcSign *logEntry)
{
    const char *input = entryInput();

    const auto header = DriverCommon::logProcSignHeaderRead(input);

    const quint16 pathLen = header.proc.path_len;

    const QString path = readPath(input + DriverCommon::logProcSignHeaderSize(), pathLen);

    setProcEntry(logEntry, header.proc, path);
    logEntry->setCreateTime(header.create_time);
    logEntry->setWritable(header.file.writable);
    logEntry->setVolumeSerial(header.file.volume_serial);
    logEntry->setFileId(header.file.file_id);
    logEntry->setUsn(header.file.usn);

    skipEntry(DriverCommon::logProcSignSize(pathLen));
}

void LogBuffer::writeEntryProcNew(const LogEntryProcNew *logEntry)
{
    const QString path = logEntry->kernelPath();
    const quint16 pathLen = pathSize(path);

    const QString inheritPath = logEntry->inheritKernelPath();
    const quint16 inheritPathLen = pathSize(inheritPath);

    char *output = appendEntry(DriverCommon::logProcNewSize(pathLen, inheritPathLen));

    const FORT_LOG_PROC_NEW_HEADER header = {
        .inherit_path_len = inheritPathLen,
        .app_id = logEntry->appId(),
        .proc = procHeader(logEntry, pathLen),
    };

    DriverCommon::logProcNewHeaderWrite(output, header);

    writePath(output + DriverCommon::logProcNewHeaderSize(), path);
    writePath(output + DriverCommon::logProcNewInheritPathOffset(pathLen), inheritPath);
}

void LogBuffer::readEntryProcNew(LogEntryProcNew *logEntry)
{
    const char *input = entryInput();

    const auto header = DriverCommon::logProcNewHeaderRead(input);

    const quint16 pathLen = header.proc.path_len;

    const QString path = readPath(input + DriverCommon::logProcNewHeaderSize(), pathLen);
    const QString inheritPath = readPath(
            input + DriverCommon::logProcNewInheritPathOffset(pathLen), header.inherit_path_len);

    setProcEntry(logEntry, header.proc, path);
    logEntry->setAppId(header.app_id);
    logEntry->setInheritKernelPath(inheritPath);

    skipEntry(DriverCommon::logProcNewSize(pathLen, header.inherit_path_len));
}

void LogBuffer::readEntryStatTraf(LogEntryStatTraf *logEntry)
{
    const char *input = entryInput();

    quint16 procCount;
    DriverCommon::logStatTrafHeaderRead(input, &procCount);

    logEntry->setProcCount(procCount);

    if (procCount != 0) {
        input += DriverCommon::logStatHeaderSize();
        logEntry->setProcTrafBytes(reinterpret_cast<const quint32 *>(input));
    }

    skipEntry(DriverCommon::logStatSize(procCount));
}

void LogBuffer::writeEntryTime(const LogEntryTime *logEntry)
{
    char *output = appendEntry(DriverCommon::logTimeSize());

    DriverCommon::logTimeWrite(output, logEntry->unixTime(), logEntry->systemTimeChanged());
}

void LogBuffer::readEntryTime(LogEntryTime *logEntry)
{
    const char *input = takeEntry(DriverCommon::logTimeSize());

    qint64 unixTime;
    int systemTimeChanged;
    DriverCommon::logTimeRead(input, &unixTime, &systemTimeChanged);

    logEntry->setSystemTimeChanged(systemTimeChanged != 0);
    logEntry->setUnixTime(unixTime);
}

void LogBuffer::writeEntryProcPid(const LogEntryProc *logEntry)
{
    char *output = appendEntry(DriverCommon::logProcPidSize());

    DriverCommon::logProcPidWrite(output, logEntry->type(), logEntry->pid());
}

void LogBuffer::readEntryProcPid(LogEntryProc *logEntry)
{
    const char *input = takeEntry(DriverCommon::logProcPidSize());

    quint32 pid;
    DriverCommon::logProcPidRead(input, &pid);

    logEntry->setPid(pid);
}

void LogBuffer::writeEntryFlowTraf(const LogEntryFlowTraf *logEntry)
{
    const quint16 flowCount = logEntry->flowCount();

    char *output = appendEntry(DriverCommon::logFlowTrafSize(flowCount));

    DriverCommon::logFlowTrafHeaderWrite(output, flowCount);

    if (flowCount != 0) {
        output += DriverCommon::logFlowTrafHeaderSize();
        memcpy(output, logEntry->flowsData(), flowCount * DriverCommon::logFlowStatSize());
    }
}

void LogBuffer::readEntryFlowTraf(LogEntryFlowTraf *logEntry)
{
    const char *input = entryInput();

    quint16 flowCount;
    DriverCommon::logFlowTrafHeaderRead(input, &flowCount);

    logEntry->setFlowCount(flowCount);

    if (flowCount != 0) {
        input += DriverCommon::logFlowTrafHeaderSize();
        logEntry->setFlowsData(input);
    }

    skipEntry(DriverCommon::logFlowTrafSize(flowCount));
}

void LogBuffer::writeEntryFlowClosed(const LogEntryFlowClosed *logEntry)
{
    char *output = appendEntry(DriverCommon::logFlowClosedSize());

    FORT_FLOW_STAT flowStat = { .flow_id = logEntry->flowId() };
    flowStat.traf.in_bytes = logEntry->inBytes();
    flowStat.traf.out_bytes = logEntry->outBytes();

    DriverCommon::logFlowClosedWrite(output, flowStat);
}

void LogBuffer::readEntryFlowClosed(LogEntryFlowClosed *logEntry)
{
    const char *input = takeEntry(DriverCommon::logFlowClosedSize());

    const FORT_FLOW_STAT flowStat = DriverCommon::logFlowClosedRead(input);

    logEntry->setFlowId(flowStat.flow_id);
    logEntry->setInBytes(flowStat.traf.in_bytes);
    logEntry->setOutBytes(flowStat.traf.out_bytes);
}

void LogBuffer::writeEntryPendingDecided(const LogEntryPendingDecided *logEntry)
{
    char *output = appendEntry(DriverCommon::logPendingDecidedSize());

    DriverCommon::logPendingDecidedWrite(output, logEntry->flowId());
}

void LogBuffer::readEntryPendingDecided(LogEntryPendingDecided *logEntry)
{
    const char *input = takeEntry(DriverCommon::logPendingDecidedSize());

    logEntry->setFlowId(DriverCommon::logPendingDecidedRead(input));
}
