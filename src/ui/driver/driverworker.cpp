#include "driverworker.h"

#include <driver/drivercommon.h>
#include <log/logbuffer.h>
#include <util/osutil.h>

DriverWorker::DriverWorker(Device &device, QObject *parent) : QObject(parent), m_device(device) { }

void DriverWorker::run()
{
    OsUtil::setCurrentThreadName("DriverWorker");

    while (readLog()) { }
}

bool DriverWorker::readLogAsync(LogBuffer *logBuffer)
{
    QMutexLocker locker(&m_mutex);

    m_cancelled = false;

    bool logBufferUsed = false;
    if (!m_logBuffer) {
        m_logBuffer = logBuffer;
        logBufferUsed = true;
    }

    m_bufferWaitCondition.wakeAll();

    return logBufferUsed;
}

void DriverWorker::cancelAsyncIo()
{
    QMutexLocker locker(&m_mutex);

    m_cancelled = true;

    if (m_isLogReading) {
        device().cancelIo(m_overlapped);

        do {
            m_cancelledWaitCondition.wait(&m_mutex);
        } while (m_isLogReading);
    }
}

void DriverWorker::close()
{
    // Held till the end: run() finds m_aborted under it, then the thread pool deletes this object
    QMutexLocker locker(&m_mutex);

    m_aborted = true;
    m_logBuffer = nullptr; // not read after the cancelling, its owner may delete it

    m_bufferWaitCondition.wakeAll();
}

bool DriverWorker::waitLogBuffer(quint32 &errorCode)
{
    QMutexLocker locker(&m_mutex);

    for (;;) {
        if (m_aborted)
            return false;

        if (m_logBuffer && !m_cancelled)
            break;

        m_bufferWaitCondition.wait(&m_mutex);
    }

    m_isLogReading = true;

    // Started under the mutex: cancelAsyncIo() finds it in the driver
    if (!device().ioctlStart(m_overlapped, DriverCommon::ioctlGetLog(), {}, m_logBuffer->array())) {
        errorCode = OsUtil::lastErrorCode();
    }

    return true;
}

void DriverWorker::emitReadLogResult(bool success, quint32 errorCode)
{
    QMutexLocker locker(&m_mutex);

    m_isLogReading = false;

    LogBuffer *logBuffer = m_logBuffer;
    m_logBuffer = nullptr;

    emit readLogResult(logBuffer, success, errorCode);

    if (m_cancelled) {
        m_cancelledWaitCondition.wakeAll();
    }
}

bool DriverWorker::readLog()
{
    quint32 errorCode = 0;

    if (!waitLogBuffer(errorCode))
        return false; // closed

    if (errorCode != 0) {
        emitReadLogResult(/*success=*/false, errorCode);
        return true;
    }

    qsizetype retSize = 0;

    const bool success = device().ioctlWait(m_overlapped, &retSize);

    if (success) {
        m_logBuffer->reset(retSize);
    } else if (!m_cancelled) {
        errorCode = OsUtil::lastErrorCode();
    }

    emitReadLogResult(success, errorCode);

    return true;
}
