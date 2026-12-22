#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QRandomGenerator>
#include <QSignalSpy>

#include <googletest.h>

#include <control/command/controlcommandmanager.h>
#include <control/controlworker.h>

class ControlWorkerRequestTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    // The server's socket of the connected worker
    QLocalSocket *connectWorker();

    // Wait till the worker reads the data
    bool sendToWorker(QLocalSocket *serverSocket, const QByteArray &data);

protected:
    QLocalServer m_server;

    QLocalSocket m_socket;
    ControlWorker m_worker { &m_socket };

    // The last request
    Control::Command m_command = Control::CommandNone;
    QVariantList m_args;
};

void ControlWorkerRequestTest::SetUp()
{
    ASSERT_TRUE(m_server.listen(
            QString("fort-test-%1").arg(QRandomGenerator::global()->generate64(), 0, 16)));

    m_worker.setServerName(m_server.fullServerName());
    m_worker.setupForAsync();

    QObject::connect(&m_worker, &ControlWorker::requestReady, &m_worker,
            [&](Control::Command command, quint32 /*requestId*/, const QVariantList &args) {
                m_command = command;
                m_args = args;
            });
}

QLocalSocket *ControlWorkerRequestTest::connectWorker()
{
    if (!m_worker.connectToServer())
        return nullptr;

    if (!m_server.hasPendingConnections() && !m_server.waitForNewConnection(5000))
        return nullptr;

    return m_server.nextPendingConnection();
}

bool ControlWorkerRequestTest::sendToWorker(QLocalSocket *serverSocket, const QByteArray &data)
{
    QSignalSpy readSpy(&m_socket, &QLocalSocket::readyRead);

    serverSocket->write(data);
    serverSocket->flush();

    return readSpy.wait();
}

TEST_F(ControlWorkerRequestTest, shortLastPart)
{
    QLocalSocket *serverSocket = connectWorker();
    ASSERT_NE(serverSocket, nullptr);

    const QByteArray data =
            ControlWorker::buildCommandData(Control::CommandProg, /*requestId=*/1, { "list" });

    // The first part is read
    ASSERT_TRUE(sendToWorker(serverSocket, data.first(data.size() - 1)));
    ASSERT_EQ(m_socket.bytesAvailable(), 0);
    ASSERT_EQ(m_command, Control::CommandNone);

    // The last part is smaller than the header
    ASSERT_TRUE(sendToWorker(serverSocket, data.last(1)));
    ASSERT_EQ(m_command, Control::CommandProg);
    ASSERT_EQ(m_args, QVariantList { "list" });
}

TEST_F(ControlWorkerRequestTest, reconnectAfterPart)
{
    QLocalSocket *serverSocket = connectWorker();
    ASSERT_NE(serverSocket, nullptr);

    const QByteArray data =
            ControlWorker::buildCommandData(Control::CommandProg, /*requestId=*/1, { "list" });

    ASSERT_TRUE(sendToWorker(serverSocket, data.first(data.size() - 1)));

    m_worker.close();

    serverSocket = connectWorker();
    ASSERT_NE(serverSocket, nullptr);

    ASSERT_TRUE(sendToWorker(serverSocket, data));
    ASSERT_EQ(m_command, Control::CommandProg);
    ASSERT_EQ(m_args, QVariantList { "list" });
}

TEST_F(ControlWorkerRequestTest, tooLargeResult)
{
    QLocalSocket *serverSocket = connectWorker();
    ASSERT_NE(serverSocket, nullptr);

    ControlWorker serverWorker(serverSocket);

    ProcessCommandResult r;
    r.ok = true;

    // Not compressible
    auto *random = QRandomGenerator::global();
    for (quint32 i = 0; i < ControlWorker::dataMaxSize; ++i) {
        r.errorMessage.append(QChar(ushort(random->bounded(0x4E00, 0x9FFF))));
    }

    QSignalSpy readSpy(&m_socket, &QLocalSocket::readyRead);
    ControlCommandManager::sendResult(&serverWorker, /*requestId=*/1, r);
    ASSERT_TRUE(readSpy.wait());

    ASSERT_EQ(m_command, Control::Rpc_Result_Error);
    ASSERT_EQ(m_args.value(1).toString(), "Too large result");
    ASSERT_TRUE(m_worker.isConnected());
}
