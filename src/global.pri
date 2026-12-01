
MOC_DIR = .moc
OBJECTS_DIR = .obj
RCC_DIR = .rcc
UI_DIR = .ui

# Version
include($$PWD/version/FortFirewallVersion.pri)

# The Windows 7 build: "CONFIG+=win7"
win7: DEFINES *= FORT_WIN7_COMPAT
