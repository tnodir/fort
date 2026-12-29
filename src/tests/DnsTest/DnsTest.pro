include(../Common/Common.pri)

HEADERS += \
    ../ProxyTest/fakeproxy.h \
    dnstestutil.h \
    tst_dns.h \
    tst_dnsclientprocess.h \
    tst_dnslocalnames.h \
    tst_dnsproxyresolver.h \
    tst_dnsproxyrouter.h \
    tst_dnsqueryprocessmatcher.h \
    tst_dnsupstream.h

SOURCES += \
    ../ProxyTest/fakeproxy.cpp \
    tst_main.cpp
