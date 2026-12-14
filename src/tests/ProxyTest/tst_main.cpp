#include "tst_proxybench.h"
#include "tst_proxycheck.h"
#include "tst_proxyhandshake.h"
#include "tst_proxyrelay.h"
#include "tst_proxyrelaystatus.h"

#include <QCoreApplication>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

int main(int argc, char *argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    ::testing::InitGoogleMock(&argc, argv);

    QCoreApplication app(argc, argv);

    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);

    const int res = RUN_ALL_TESTS();

    WSACleanup();

    return res;
}
