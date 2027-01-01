include(../Common/Common.pri)

HEADERS += \
    testconfwalkers.h \
    testrpcclient.h \
    tst_appinfomanager.h \
    tst_appsignutil.h \
    tst_apptranslator.h \
    tst_autoupdate.h \
    tst_bitutil.h \
    tst_confutil.h \
    tst_connfilter.h \
    tst_connfilterappfile.h \
    tst_connfilterbind.h \
    tst_connfiltercountry.h \
    tst_connfilterpath.h \
    tst_connfilterproxy.h \
    tst_connlistfilter.h \
    tst_connlistmodel.h \
    tst_consoleinput.h \
    tst_controlcommandutil.h \
    tst_controlhelputil.h \
    tst_controlmanager.h \
    tst_controlruletextutil.h \
    tst_controlworker.h \
    tst_controlworkerrequest.h \
    tst_countrytable.h \
    tst_cryptutil.h \
    tst_dateutil.h \
    tst_dnsmanagerrpc.h \
    tst_expiringhash.h \
    tst_filesecurityutil.h \
    tst_fileutil.h \
    tst_filterline.h \
    tst_formatutil.h \
    tst_fortsettings.h \
    tst_groupfilter.h \
    tst_idspackutil.h \
    tst_ioccontainer.h \
    tst_jsonfilter.h \
    tst_lookupservice.h \
    tst_netadapter.h \
    tst_netdownloader.h \
    tst_netutil.h \
    tst_osutil.h \
    tst_processinfo.h \
    tst_regvaluebackup.h \
    tst_ruletextparser.h \
    tst_serviceinfomanager.h \
    tst_servicepipe.h \
    tst_sortedindexes.h \
    tst_stringutil.h \
    tst_taskinfo.h \
    tst_taskinfozonedownloader.h \
    tst_timeperiod.h \
    tst_uitestutil.h \
    tst_virustotalcache.h \
    tst_virustotallimiter.h \
    tst_virustotalmanager.h \
    tst_virustotalmanagerrpc.h \
    tst_virustotalutil.h \
    tst_wildmatch.h \
    tst_workermanager.h

SOURCES += \
    tst_main.cpp

# Test Data
RESOURCES += data.qrc
