include(../global.pri)

CONFIG -= qt debug_and_release
CONFIG += console

TARGET = FortCtl
TEMPLATE = app

SOURCES += \
    main.cpp

# Windows
RC_FILE = FortCtl.rc
OTHER_FILES += $${RC_FILE}
