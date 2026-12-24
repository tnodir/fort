#include "tst_activity.h"
#include "tst_activityhistory.h"
#include "tst_activitytreemodel.h"
#include "tst_connhistorymodel.h"
#include "tst_conntraf.h"
#include "tst_trafhistorymodel.h"

#include <QCoreApplication>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

int main(int argc, char *argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    ::testing::InitGoogleMock(&argc, argv);

    QCoreApplication app(argc, argv);

    return RUN_ALL_TESTS();
}
