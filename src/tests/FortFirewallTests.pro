TEMPLATE = subdirs

SUBDIRS = \
    ActivityTest \
    Common \
    ConfTest \
    DnsTest \
    LogBufferTest \
    LogReaderTest \
    ProxyTest \
    StatTest \
    UtilTest

ActivityTest.depends = Common
ConfTest.depends = Common
DnsTest.depends = Common
LogBufferTest.depends = Common
LogReaderTest.depends = Common
ProxyTest.depends = Common
StatTest.depends = Common
UtilTest.depends = Common
