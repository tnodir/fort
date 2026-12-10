
include($$PWD/FortFirewallUI-include.pri)

# Link to a static library
LIBS *= -L$$builddir/ui
LIBS *= -lFortFirewallUILib
PRE_TARGETDEPS *= $$builddir/ui/FortFirewallUILib.lib

# DNS
include($$PWD/../dns/FortFirewallDns.pri)

# Proxy
include($$PWD/../proxy/FortFirewallProxy.pri)

# Windows
LIBS *= -lcrypt32 -liphlpapi -lmpr -lntdll -lwinmm -lwintrust
