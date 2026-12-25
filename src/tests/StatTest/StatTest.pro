include(../Common/Common.pri)

HEADERS += \
    tst_appselection.h \
    tst_appstatmodel.h \
    tst_connrowcomparator.h \
    tst_connselection.h \
    tst_conntextmatcher.h \
    tst_pendingconncards.h \
    tst_pendingconnmanager.h \
    tst_publisherfield.h \
    tst_filechangefield.h \
    tst_headerstate.h \
    tst_stat.h \
    tst_traflistmodel.h \
    tst_virustotalfield.h

SOURCES += \
    tst_main.cpp

# Test Data
RESOURCES += data.qrc
