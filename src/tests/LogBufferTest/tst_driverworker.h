#pragma once

#include <QAtomicInt>
#include <QPointer>
#include <QThreadPool>

#include <googletest.h>

#include <driver/driverworker.h>
#include <log/logbuffer.h>

class DriverWorkerTest : public Test
{
protected:
    void countResults(DriverWorker &worker)
    {
        QObject::connect(
                &worker, &DriverWorker::readLogResult, &worker, [&] { m_resultCount.ref(); },
                Qt::DirectConnection);
    }

    // Not opened: a started reading fails at once with a result
    Device m_device;

    QAtomicInt m_resultCount;
};

TEST_F(DriverWorkerTest, readWithoutDevice)
{
    LogBuffer logBuffer;

    DriverWorker worker(m_device);
    countResults(worker);

    // Closed by the result, else run() waits for the next buffer
    QObject::connect(
            &worker, &DriverWorker::readLogResult, &worker,
            [&](LogBuffer *resultBuffer, bool success) {
                ASSERT_EQ(resultBuffer, &logBuffer);
                ASSERT_FALSE(success);
                QThreadPool::globalInstance()->start([&] { worker.close(); });
            },
            Qt::DirectConnection);

    ASSERT_TRUE(worker.readLogAsync(&logBuffer));

    worker.run();
    QThreadPool::globalInstance()->waitForDone();

    ASSERT_EQ(m_resultCount.loadRelaxed(), 1);
}

// The buffer's owner may delete it after the cancelling
TEST_F(DriverWorkerTest, closeWithUnreadBuffer)
{
    LogBuffer logBuffer;

    DriverWorker worker(m_device);
    countResults(worker);

    ASSERT_TRUE(worker.readLogAsync(&logBuffer));
    worker.cancelAsyncIo();
    worker.close();

    worker.run();

    ASSERT_EQ(m_resultCount.loadRelaxed(), 0);
}

TEST_F(DriverWorkerTest, closeRunningWithUnreadBuffer)
{
    constexpr int iterationsCount = 1000;

    LogBuffer logBuffer;
    QThreadPool threadPool;

    for (int i = 0; i < iterationsCount; ++i) {
        QPointer<DriverWorker> worker(new DriverWorker(m_device)); // autoDelete = true
        countResults(*worker);

        ASSERT_TRUE(worker->readLogAsync(&logBuffer));
        worker->cancelAsyncIo();

        threadPool.start(worker);
        worker->close();
        threadPool.waitForDone();

        ASSERT_TRUE(worker.isNull());
        ASSERT_EQ(m_resultCount.loadRelaxed(), 0);
    }
}
