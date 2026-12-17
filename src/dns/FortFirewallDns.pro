include(../global.pri)

include(FortFirewallDns-include.pri)

CONFIG -= debug_and_release
CONFIG += staticlib

TARGET = FortFirewallDnsLib
TEMPLATE = lib

SOURCES += \
    dns/aresprivate.c \
    dns/dnsanswer.cpp \
    dns/dnsclientanswer.cpp \
    dns/dnsetwlistener.cpp \
    dns/dnshttpsbaseresolver.cpp \
    dns/dnshttpsresolver.cpp \
    dns/dnshttpsserver.cpp \
    dns/dnslistener.cpp \
    dns/dnsmulticastresolver.cpp \
    dns/dnsproxyconn.cpp \
    dns/dnsproxyresolver.cpp \
    dns/dnsplainresolver.cpp \
    dns/dnsquery.cpp \
    dns/dnsqueryprocessmatcher.cpp \
    dns/dnsresolver.cpp \
    dns/dnsserversresolver.cpp \
    dns/dnsserverstest.cpp \
    dns/dnsutil.cpp

HEADERS += \
    dns/aresprivate.h \
    dns/dnsaddresses.h \
    dns/dnsanswer.h \
    dns/dnsclientanswer.h \
    dns/dnsetwlistener.h \
    dns/dnshttpsbaseresolver.h \
    dns/dnshttpsresolver.h \
    dns/dnshttpsserver.h \
    dns/dnslistener.h \
    dns/dnsmulticastresolver.h \
    dns/dnsproxyconn.h \
    dns/dnsproxyresolver.h \
    dns/dnsplainresolver.h \
    dns/dnsquery.h \
    dns/dnsqueryevent.h \
    dns/dnsqueryprocessmatcher.h \
    dns/dnsrequest.h \
    dns/dnsresolver.h \
    dns/dnsserversresolver.h \
    dns/dnsserverstest.h \
    dns/dnsutil.h

# DNS over HTTP/3
!win7 {
    SOURCES += dns/dnshttp3resolver.cpp
    HEADERS += dns/dnshttp3resolver.h
}

# 3rd party integrations
include(3rdparty/c-ares.pri)
