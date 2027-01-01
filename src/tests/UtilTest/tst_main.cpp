#include "tst_appinfomanager.h"
#include "tst_appsignutil.h"
#include "tst_apptranslator.h"
#include "tst_autoupdate.h"
#include "tst_bitutil.h"
#include "tst_confutil.h"
#include "tst_connfilter.h"
#include "tst_connfilterappfile.h"
#include "tst_connfilterbind.h"
#include "tst_connfiltercountry.h"
#include "tst_connfilterpath.h"
#include "tst_connfilterproxy.h"
#include "tst_connlistfilter.h"
#include "tst_connlistmodel.h"
#include "tst_consoleinput.h"
#include "tst_controlcommandutil.h"
#include "tst_controlhelputil.h"
#include "tst_controlmanager.h"
#include "tst_controlruletextutil.h"
#include "tst_controlworker.h"
#include "tst_controlworkerrequest.h"
#include "tst_countrytable.h"
#include "tst_cryptutil.h"
#include "tst_dateutil.h"
#include "tst_dnsmanagerrpc.h"
#include "tst_expiringhash.h"
#include "tst_filesecurityutil.h"
#include "tst_fileutil.h"
#include "tst_filterline.h"
#include "tst_formatutil.h"
#include "tst_fortsettings.h"
#include "tst_groupfilter.h"
#include "tst_idspackutil.h"
#include "tst_ioccontainer.h"
#include "tst_jsonfilter.h"
#include "tst_lookupservice.h"
#include "tst_netadapter.h"
#include "tst_netdownloader.h"
#include "tst_netutil.h"
#include "tst_osutil.h"
#include "tst_processinfo.h"
#include "tst_regvaluebackup.h"
#include "tst_ruletextparser.h"
#include "tst_serviceinfomanager.h"
#include "tst_servicepipe.h"
#include "tst_sortedindexes.h"
#include "tst_stringutil.h"
#include "tst_taskinfo.h"
#include "tst_taskinfozonedownloader.h"
#include "tst_timeperiod.h"
#include "tst_uitestutil.h"
#include "tst_virustotalcache.h"
#include "tst_virustotallimiter.h"
#include "tst_virustotalmanager.h"
#include "tst_virustotalmanagerrpc.h"
#include "tst_virustotalutil.h"
#include "tst_wildmatch.h"
#include "tst_workermanager.h"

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
