include(../Common/Common.pri)

# sqlite3_commit_hook()
INCLUDEPATH *= $$PWD/../../3rdparty/sqlite

HEADERS += \
    tst_activity.h \
    tst_activityhistory.h \
    tst_activitytreemodel.h \
    tst_connhistorymodel.h \
    tst_conntraf.h \
    tst_trafhistorymodel.h

SOURCES += \
    tst_main.cpp
