include(../Common/Common.pri)

# sqlite3_commit_hook()
INCLUDEPATH *= $$PWD/../../3rdparty/sqlite

HEADERS += \
    tst_activity.h

SOURCES += \
    tst_main.cpp
