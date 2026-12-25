#include "tst_appselection.h"
#include "tst_appstatmodel.h"
#include "tst_connrowcomparator.h"
#include "tst_connselection.h"
#include "tst_conntextmatcher.h"
#include "tst_pendingconncards.h"
#include "tst_pendingconnmanager.h"
#include "tst_filechangefield.h"
#include "tst_headerstate.h"
#include "tst_publisherfield.h"
#include "tst_stat.h"
#include "tst_traflistmodel.h"
#include "tst_virustotalfield.h"

#include <QApplication>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <fortmanager.h>

int main(int argc, char *argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    ::testing::InitGoogleMock(&argc, argv);

    QApplication app(argc, argv);

    FortManager::setupResources();

    return RUN_ALL_TESTS();
}
