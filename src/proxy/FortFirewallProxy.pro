include(../global.pri)

include(FortFirewallProxy-include.pri)

CONFIG -= debug_and_release
CONFIG += staticlib

TARGET = FortFirewallProxyLib
TEMPLATE = lib

SOURCES += \
    proxy/httpconnecthandshake.cpp \
    proxy/proxycheck.cpp \
    proxy/proxyhandshake.cpp \
    proxy/proxyrelay.cpp \
    proxy/proxyrelayconn.cpp \
    proxy/proxyrelayio.cpp \
    proxy/proxyrelaylistener.cpp \
    proxy/proxyrelayloop.cpp \
    proxy/proxyrelaypipe.cpp \
    proxy/proxyrelayproxyconn.cpp \
    proxy/proxyrelaytcplistener.cpp \
    proxy/proxyrelayudpassoc.cpp \
    proxy/proxyrelayudplistener.cpp \
    proxy/proxyrelayutil.cpp \
    proxy/proxytunnel.cpp \
    proxy/socks5handshake.cpp

HEADERS += \
    proxy/httpconnecthandshake.h \
    proxy/proxy_types.h \
    proxy/proxycheck.h \
    proxy/proxyhandshake.h \
    proxy/proxyredirect.h \
    proxy/proxyrelay.h \
    proxy/proxyrelayconn.h \
    proxy/proxyrelayio.h \
    proxy/proxyrelaylistener.h \
    proxy/proxyrelayloop.h \
    proxy/proxyrelaypipe.h \
    proxy/proxyrelayproxyconn.h \
    proxy/proxyrelayproxystate.h \
    proxy/proxyrelaytcplistener.h \
    proxy/proxyrelayudpassoc.h \
    proxy/proxyrelayudplistener.h \
    proxy/proxyrelayutil.h \
    proxy/proxyserver.h \
    proxy/proxytunnel.h \
    proxy/socks5handshake.h
