TEMPLATE = subdirs

SUBDIRS += \
    dns \
    fortctl \
    proxy \
    ui \
    ui_bin

dns.file = dns/FortFirewallDns.pro

fortctl.file = fortctl/FortCtl.pro

proxy.file = proxy/FortFirewallProxy.pro

ui.depends = dns proxy
ui.file = ui/FortFirewallUI.pro

ui_bin.depends = ui
ui_bin.file = ui_bin/FortFirewallUIBin.pro

# Tests
tests {
    SUBDIRS += \
        driver \
        tests

    driver.file = driver/FortFirewallDriver.pro

    tests.depends = ui
    tests.file = tests/FortFirewallTests.pro
}

# Driver Payload
driver_payload {
    SUBDIRS += \
        driver_payload

    driver_payload.depends = ui
    driver_payload.file = driver_payload/FortFirewallDriverPayload.pro
}
