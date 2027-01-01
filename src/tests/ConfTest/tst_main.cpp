#include "tst_appfilemanager.h"
#include "tst_appfilemanageralert.h"
#include "tst_appfilemanagerprocstart.h"
#include "tst_appfilemanagerservice.h"
#include "tst_appfilesnapshot.h"
#include "tst_appinfocache.h"
#include "tst_applistmodel.h"
#include "tst_apppathchecker.h"
#include "tst_apppublisher.h"
#include "tst_confappmanager.h"
#include "tst_confbindmanager.h"
#include "tst_confmigration.h"
#include "tst_confproxymanager.h"
#include "tst_confpublishermanager.h"
#include "tst_confrulemanager.h"
#include "tst_confscenariomanager.h"
#include "tst_confzonemanager.h"
#include "tst_controlcommandlist.h"
#include "tst_controlcommandmode.h"
#include "tst_controlcommandobject.h"
#include "tst_dbquery.h"
#include "tst_overviewmodel.h"
#include "tst_rulelistmodel.h"
#include "tst_sqlitedb.h"
#include "tst_suspiciousfile.h"

#include <QCoreApplication>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <fortmanager.h>

int main(int argc, char *argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    ::testing::InitGoogleMock(&argc, argv);

    QCoreApplication app(argc, argv);

    FortManager::setupResources();

    return RUN_ALL_TESTS();
}
