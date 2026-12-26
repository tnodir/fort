#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QRandomGenerator>

#include <memory>

#include <googletest.h>

#include <control/servicepipe.h>
#include <util/osutil.h>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

class ServicePipeTest : public Test
{
protected:
    const QString m_name =
            QString("fort-test-%1").arg(QRandomGenerator::global()->generate64(), 0, 16);
};

TEST_F(ServicePipeTest, nameTaken)
{
    ServicePipe pipe;
    {
        ServicePipe firstPipe;
        ASSERT_TRUE(firstPipe.create(m_name));
        ASSERT_FALSE(pipe.create(m_name));
    }
    ASSERT_TRUE(pipe.create(m_name));
}

TEST_F(ServicePipeTest, clientRefused)
{
    ServicePipe pipe;
    ASSERT_TRUE(pipe.create(m_name));

    const QString path = R"(\\.\pipe\)" + m_name;
    const HANDLE handle = CreateFileW(qUtf16Printable(path), GENERIC_READ | GENERIC_WRITE, 0,
            nullptr, OPEN_EXISTING, 0, nullptr);
    const DWORD error = GetLastError();

    ASSERT_EQ(handle, INVALID_HANDLE_VALUE);
    ASSERT_EQ(error, ERROR_PIPE_BUSY);
}

TEST_F(ServicePipeTest, connectedClient)
{
    QLocalServer server;
    ASSERT_TRUE(server.listen(m_name));

    QLocalSocket client;
    client.connectToServer(m_name);
    ASSERT_TRUE(client.waitForConnected(5000));
    ASSERT_TRUE(server.hasPendingConnections() || server.waitForNewConnection(5000));

    std::unique_ptr<QLocalSocket> serverSocket(server.nextPendingConnection());
    serverSocket->setParent(nullptr);
    server.close();

    // The server's end of the connection is open
    ServicePipe pipe;
    ASSERT_FALSE(pipe.create(m_name));

    // The client's end is still open
    serverSocket.reset();
    ASSERT_EQ(client.state(), QLocalSocket::ConnectedState);
    ASSERT_TRUE(pipe.create(m_name));
}

TEST_F(ServicePipeTest, listenByUser)
{
    if (OsUtil::isUserAdmin()) {
        GTEST_SKIP() << "Not for an administrator";
    }

    ServicePipe pipe;
    ASSERT_TRUE(pipe.create(m_name));

    QLocalServer server;
    ASSERT_FALSE(server.listen(m_name));
}

TEST_F(ServicePipeTest, listenByAdmin)
{
    if (!OsUtil::isUserAdmin()) {
        GTEST_SKIP() << "Requires an administrator";
    }

    QLocalServer server;
    {
        ServicePipe pipe;
        ASSERT_TRUE(pipe.create(m_name));
        ASSERT_TRUE(server.listen(m_name));
    }

    QLocalSocket client;
    client.connectToServer(m_name);
    ASSERT_TRUE(client.waitForConnected(5000));
    ASSERT_TRUE(server.hasPendingConnections() || server.waitForNewConnection(5000));
}
