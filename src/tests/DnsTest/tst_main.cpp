#include "tst_dns.h"
#include "tst_dnsclientprocess.h"
#include "tst_dnslocalnames.h"
#include "tst_dnsproxyresolver.h"
#include "tst_dnsproxyrouter.h"
#include "tst_dnsqueryprocessmatcher.h"
#include "tst_dnsupstream.h"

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
