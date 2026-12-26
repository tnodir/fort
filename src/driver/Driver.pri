include($$PWD/Driver-include.pri)

SOURCES += \
    $$PWD/common/fortcmnutl.c \
    $$PWD/common/fortconf.c \
    $$PWD/common/fortconf_app.c \
    $$PWD/common/fortconf_bind.c \
    $$PWD/common/fortconf_conn.c \
    $$PWD/common/fortconf_proxy.c \
    $$PWD/common/fortconf_valid.c \
    $$PWD/common/fortcountry.c \
    $$PWD/common/fortlog.c \
    $$PWD/common/fortprov.c \
    $$PWD/common/fort_wildmatch.c

HEADERS += \
    $$PWD/common/common.h \
    $$PWD/common/common_types.h \
    $$PWD/common/fortcmnutl.h \
    $$PWD/common/fortconf.h \
    $$PWD/common/fortconf_app.h \
    $$PWD/common/fortconf_bind.h \
    $$PWD/common/fortconf_conn.h \
    $$PWD/common/fortconf_proxy.h \
    $$PWD/common/fortconf_valid.h \
    $$PWD/common/fortcountry.h \
    $$PWD/common/fortdef.h \
    $$PWD/common/fortguid.h \
    $$PWD/common/fortioctl.h \
    $$PWD/common/fortlog.h \
    $$PWD/common/fortprov.h \
    $$PWD/common/fort_wildmatch.h
