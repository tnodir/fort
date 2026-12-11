include($$PWD/FortFirewallProxy-include.pri)

# Link to a static library
LIBS *= -L$$builddir/proxy
LIBS *= -lFortFirewallProxyLib
PRE_TARGETDEPS *= $$builddir/proxy/FortFirewallProxyLib.lib
