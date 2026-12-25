#include "setupdnspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <dns/dnsmanager.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <form/opt/pages/dnspage.h>
#include <fortglobal.h>
#include <fortsettings.h>

SetupDnsPage::SetupDnsPage(OptionsController *ctrl, QWidget *parent) : SetupBasePage(ctrl, parent)
{
    setupUi();
}

QString SetupDnsPage::title() const
{
    return tr("DNS");
}

QString SetupDnsPage::descriptionText() const
{
    return tr("Fort Firewall can resolve the host names of the sites itself. It's needed to filter "
              "the programs' connections by the host names and to block the names of the Hosts "
              "Zones, e.g. of the ads.\n"
              "\n"
              "If you don't need it, leave it off.");
}

void SetupDnsPage::onAboutToSave()
{
    saveDnsFilterEnabled();
    saveServers();
}

void SetupDnsPage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    m_labelNoService->setText(
            tr("The DNS filter works only with Fort Firewall's Windows Service: install it first"));

    m_cbDnsFilterEnabled->setText(tr("Filter DNS"));
    m_labelServers->setText(tr("DNS provider:"));
    DnsPage::retranslateServersComboBox(m_comboServers);

    m_labelNrptIgnored->setText(DnsPage::nrptRuleIgnoredText());
}

QStringList SetupDnsPage::hintTexts() const
{
    return {
        tr("The programs resolving the names by DNS over HTTPS themselves, e.g. the browsers with "
           "Secure DNS, bypass it."),
        tr("The adapters' DNS servers are the ones of your network. The providers get the names by "
           "an encrypted connection."),
    };
}

void SetupDnsPage::setupUi()
{
    // No Service's Warning
    m_labelNoService = ControlUtil::createLabel();

    auto noServiceWarning = createNoServiceWarning(m_labelNoService);

    // Filter DNS
    setupDnsFilterEnabled();

    // Servers Row
    auto serversRow = setupServersRow();

    // Ignored NRPT Rule's Warning
    m_labelNrptIgnored = ControlUtil::createLabel();

    auto nrptIgnoredWarning = ControlUtil::createWarning(m_labelNrptIgnored);
    if (!DnsManager::isNrptRuleIgnored()) {
        nrptIgnoredWarning->hide();
    }

    auto layout = new QVBoxLayout();
    layout->addWidget(noServiceWarning);
    addWidgetWithHint(layout, m_cbDnsFilterEnabled);
    addWidgetWithHint(layout, serversRow);
    layout->addWidget(nrptIgnoredWarning);

    setupPageLayout(layout);
}

void SetupDnsPage::setupDnsFilterEnabled()
{
    m_cbDnsFilterEnabled = ControlUtil::createCheckBox();
    m_cbDnsFilterEnabled->setObjectName("cbDnsFilterEnabled");
    m_cbDnsFilterEnabled->setChecked(conf().dnsForwarderEnabled());
    m_cbDnsFilterEnabled->setEnabled(Fort::settings()->hasService());
}

QWidget *SetupDnsPage::setupServersRow()
{
    m_labelServers = ControlUtil::createLabel();

    m_comboServers = DnsPage::createServersComboBox(ini().dnsServers());
    m_comboServers->setObjectName("comboServers");

    auto row =
            ControlUtil::wrapToWidget(ControlUtil::createRowLayout(m_labelServers, m_comboServers));
    row->setEnabled(Fort::settings()->hasService());

    return row;
}

void SetupDnsPage::saveDnsFilterEnabled()
{
    const bool enabled = m_cbDnsFilterEnabled->isChecked();

    if (enabled == Fort::conf().dnsForwarderEnabled())
        return;

    conf().setDnsForwarderEnabled(enabled);
    ctrl()->setFlagsEdited();
}

void SetupDnsPage::saveServers()
{
    // The custom ones are kept
    if (m_comboServers->currentIndex() < 0)
        return;

    const QStringList servers = m_comboServers->currentData().toStringList();

    if (servers == Fort::ini().dnsServers())
        return;

    ini().setDnsServers(servers);
    ctrl()->setIniEdited();
}
