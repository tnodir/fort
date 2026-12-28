#include "dnspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <dns/dnshttpsserver.h>
#include <dns/dnsserverstest.h>
#include <dns/dnsutil.h>

#include <conf/inioptions.h>
#include <dns/dnsmanager.h>
#include <dns/dnsprovider.h>
#include <form/controls/controlutil.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/selector/hostzonesselector.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>
#include <fortsettings.h>

using namespace Fort;

DnsPage::DnsPage(OptionsController *ctrl, QWidget *parent) : OptBasePage(ctrl, parent)
{
    setupUi();
}

void DnsPage::onResetToDefault()
{
    m_cbDnsFilterEnabled->setChecked(false);
    m_editServers->clear();
    m_cbRedirectByNrpt->setChecked(true);
    m_cbAllowUnqualifiedQuery->setChecked(true);
    m_cbBlockPorts->setChecked(false);
    m_cbLogQueries->setChecked(false);

    m_btBlockZones->setMask(0);
    onBlockZonesEdited();
}

void DnsPage::onRetranslateUi()
{
    m_labelNoService->setText(tr("Without the Service, the DNS options don't work"));

    m_gbForwarder->setTitle(tr("DNS Forwarder"));

    m_cbDnsFilterEnabled->setText(tr("Filter DNS"));
    m_cbDnsFilterEnabled->setToolTip(
            tr("Resolve the host names by the upstream DNS servers,\n"
               "adding the addresses of the Hosts Zones "
               "used by the IP Addresses, Programs and Rules\n"
               "and of the host() filters before answering;\n"
               "the names of the Block Zones are not found (only with the Service).\n"
               "\n"
               "The programs resolving the names by DNS over HTTPS themselves,\n"
               "e.g. the browsers with Secure DNS, bypass the DNS Forwarder"));
    retranslateServers();
    m_cbRedirectByNrpt->setText(tr("Redirect the system's DNS queries by an NRPT rule"));
    m_cbRedirectByNrpt->setToolTip(
            tr("Send the system's DNS queries to the DNS Forwarder\n"
               "by a rule of the Name Resolution Policy Table.\n"
               "\n"
               "With any such rule Chrome and Edge resolve the names by the system\n"
               "instead of their own DNS client:\n"
               "they don't get the HTTPS records and don't use Encrypted Client Hello.\n"
               "\n"
               "Without the rule set the network adapters' DNS servers to 127.0.0.1 and ::1,\n"
               "and the upstream DNS servers here:\n"
               "then no name is resolved while the DNS Forwarder doesn't work,\n"
               "e.g. DNS isn't filtered or Fort Firewall's Service is stopped"));
    m_cbAllowUnqualifiedQuery->setText(tr("Resolve the single-label names without a DNS suffix"));
    m_cbAllowUnqualifiedQuery->setToolTip(
            tr("Send the names without a dot, e.g. \"nas\", to the DNS Forwarder\n"
               "even if no network adapter has a DNS suffix:\n"
               "it finds them by the upstream DNS servers, LLMNR and mDNS.\n"
               "\n"
               "Fort Firewall's Service sets the DNS Client's "
               "\"AllowUnqualifiedQuery\" registry value\n"
               "while DNS is filtered and then restores the previous one.\n"
               "\n"
               "Only with the NRPT rule above"));
    m_cbBlockPorts->setText(tr("Block ports 53 and 853 for other programs"));
    m_cbBlockPorts->setToolTip(
            tr("Block the connections of the programs other than Fort Firewall's Service\n"
               "to the DNS servers' port 53 "
               "and to the DNS over TLS and over QUIC servers' port 853,\n"
               "while DNS is filtered:\n"
               "they can't resolve the names past the DNS Forwarder by these protocols.\n"
               "The programs using their own DNS resolver instead of the system's one\n"
               "can't resolve the names at all.\n"
               "\n"
               "Turn it on after checking that the names are resolved with DNS filtered:\n"
               "while the DNS Forwarder fails, e.g. its port is blocked by a VPN,\n"
               "no name is resolved.\n"
               "\n"
               "DNS over HTTPS goes to the port 443 of the web sites, which isn't blocked"));
    retranslateLogQueries();
    m_labelBlockZones->setText(tr("Block Zones:"));
    m_labelBlockZones->setToolTip(tr("The names of the enabled Hosts Zones are not found,\n"
                                     "even if a host() filter lists them"));
    m_btBlockZones->retranslateUi();

    updateForwarderErrorWarning();
}

void DnsPage::retranslateServers()
{
    m_labelServers->setText(tr("Upstream DNS servers:"));
    retranslateServersComboBox(m_comboServers);
    m_btTest->setText(tr("Test"));
    m_btTest->setToolTip(tr("Ask each server for \"example.com\" and check "
                            "that the system's DNS queries\n"
                            "are sent to the DNS Forwarder (only with the Service)"));
    m_editServers->setPlaceholderText(adaptersServersText());
#if defined(FORT_WIN7_COMPAT)
    m_editServers->setToolTip(tr("A server per line:\n"
                                 "addresses, e.g. \"1.1.1.1\",\n"
                                 "or DNS over HTTPS URLs with the server's address,\n"
                                 "e.g. \"https://dns.example/dns-query?ip=192.0.2.1\""));
#else
    m_editServers->setToolTip(
            tr("A server per line, all of one protocol:\n"
               "addresses, e.g. \"1.1.1.1\",\n"
               "DNS over HTTPS URLs with the server's address,\n"
               "e.g. \"https://dns.example/dns-query?ip=192.0.2.1\",\n"
               "or DNS over HTTP/3 ones, e.g. \"h3://dns.example/dns-query?ip=192.0.2.1\""));
#endif
    m_labelMixedServers->setText(mixedServersText());
    updateTestResults();
}

void DnsPage::retranslateLogQueries()
{
    m_cbLogQueries->setText(tr("Collect the programs' queries to the DNS Forwarder"));
    m_cbLogQueries->setToolTip(
            tr("Show the programs' connections to the DNS Forwarder in the Connections,\n"
               "when the \"Collect allowed connections\" option is on,\n"
               "both in the Options and for the program itself.\n"
               "\n"
               "With \"Alerted only\" on, only the alerted programs' queries are shown.\n"
               "\n"
               "Each query takes a row: the old connections are removed sooner by their limit.\n"
               "\n"
               "The names resolved by the system are asked by its DNS Client (svchost.exe),\n"
               "not by the program itself"));
}

void DnsPage::retranslateServersComboBox(QComboBox *c)
{
    c->setItemText(0, adaptersServersText());
    c->setPlaceholderText(tr("Custom"));
}

void DnsPage::setupUi()
{
    // No Service's Warning
    m_labelNoService = ControlUtil::createLabel();

    auto noServiceWarning = createNoServiceWarning(m_labelNoService);

    // DNS Forwarder Group Box
    setupForwarderBox();

    // DNS Forwarder's Error Warning
    setupForwarderErrorWarning();

    auto colLayout = new QVBoxLayout();
    colLayout->setSpacing(10);
    colLayout->addWidget(noServiceWarning);
    colLayout->addWidget(m_gbForwarder);
    colLayout->addStretch();
    colLayout->addWidget(m_forwarderErrorWarning);

    // Main layout
    auto layout = new QHBoxLayout();
    layout->addLayout(colLayout);
    layout->addStretch();

    this->setLayout(layout);

    // After the warnings are in the layout: a parentless widget shown is a window
    updateMixedServersWarning(ini().dnsServers());
    updateForwarderErrorWarning();
}

void DnsPage::setupForwarderBox()
{
    m_cbDnsFilterEnabled =
            ControlUtil::createCheckBox(conf().dnsForwarderEnabled(), [&](bool checked) {
                conf().setDnsForwarderEnabled(checked);
                ctrl()->setFlagsEdited();
            });
    m_cbDnsFilterEnabled->setObjectName("cbDnsFilterEnabled");

    // Servers Row
    auto serversLayout = setupServersLayout();

    m_cbRedirectByNrpt = ControlUtil::createCheckBox(ini().dnsRedirectByNrpt(), [&](bool checked) {
        ini().setDnsRedirectByNrpt(checked);
        ctrl()->setIniEdited();
    });
    m_cbRedirectByNrpt->setObjectName("cbRedirectByNrpt");

    m_cbAllowUnqualifiedQuery =
            ControlUtil::createCheckBox(ini().dnsAllowUnqualifiedQuery(), [&](bool checked) {
                ini().setDnsAllowUnqualifiedQuery(checked);
                ctrl()->setIniEdited();
            });
    m_cbAllowUnqualifiedQuery->setObjectName("cbAllowUnqualifiedQuery");

    m_cbBlockPorts = ControlUtil::createCheckBox(conf().blockDnsPorts(), [&](bool checked) {
        conf().setBlockDnsPorts(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbBlockPorts->setObjectName("cbBlockPorts");

    m_cbLogQueries = ControlUtil::createCheckBox(conf().logDnsQueries(), [&](bool checked) {
        conf().setLogDnsQueries(checked);
        ctrl()->setFlagsEdited();
    });
    m_cbLogQueries->setObjectName("cbLogQueries");

    // Block Zones Row
    auto blockZonesLayout = setupBlockZonesLayout();

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbDnsFilterEnabled);
    layout->addLayout(serversLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_cbRedirectByNrpt);
    layout->addWidget(m_cbAllowUnqualifiedQuery);
    layout->addWidget(m_cbBlockPorts);
    layout->addWidget(m_cbLogQueries);
    layout->addLayout(blockZonesLayout);

    m_gbForwarder = new QGroupBox();
    m_gbForwarder->setLayout(layout);
}

QLayout *DnsPage::setupServersLayout()
{
    m_labelServers = ControlUtil::createLabel();

    setupComboServers();
    setupTestButton();
    setupEditServers();
    setupMixedServersWarning();
    setupTestResults();

    auto layout = new QVBoxLayout();
    layout->addLayout(ControlUtil::createHLayoutByWidgets(
            { m_labelServers, /*stretch*/ nullptr, m_comboServers, m_btTest }, /*margin=*/0));
    layout->addWidget(m_editServers);
    layout->addWidget(m_mixedServersWarning);
    layout->addWidget(m_editTestResults);

    return layout;
}

void DnsPage::setupComboServers()
{
    m_comboServers = createServersComboBox(ini().dnsServers());
    m_comboServers->setObjectName("comboServers");

    connect(m_comboServers, QOverload<int>::of(&QComboBox::activated), this, [&](int index) {
        m_editServers->setPlainText(m_comboServers->itemData(index).toStringList().join('\n'));
    });
}

QComboBox *DnsPage::createServersComboBox(const QStringList &servers)
{
    auto c = ControlUtil::createComboBox();

    c->addItem(QString(), QStringList());

    for (const DnsProvider &provider : DnsProvider::readList()) {
        c->addItem(provider.title, provider.servers);
    }

    c->setCurrentIndex(c->findData(servers));

    return c;
}

void DnsPage::setupTestButton()
{
    m_btTest = ControlUtil::createButton(":/icons/play.png", [&] { testServers(); });
    m_btTest->setObjectName("btTest");

    m_btTest->setEnabled(settings()->hasService());
}

void DnsPage::setupEditServers()
{
    m_editServers = new PlainTextEdit();
    m_editServers->setObjectName("editServers");
    m_editServers->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editServers->setMinimumWidth(400);
    m_editServers->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_editServers->setFixedHeight(80); // 4 lines
    m_editServers->setText(ini().dnsServers().join('\n'));

    connect(m_editServers, &QPlainTextEdit::textChanged, this, [&] {
        const QStringList servers = DnsUtil::splitServers(m_editServers->toPlainText());

        ini().setDnsServers(servers);
        ctrl()->setIniEdited();

        m_comboServers->setCurrentIndex(m_comboServers->findData(servers));

        updateMixedServersWarning(servers);
    });
}

void DnsPage::setupMixedServersWarning()
{
    m_labelMixedServers = ControlUtil::createLabel();

    m_mixedServersWarning = ControlUtil::createWarning(m_labelMixedServers);
}

void DnsPage::setupTestResults()
{
    m_editTestResults = new PlainTextEdit();
    m_editTestResults->setObjectName("editTestResults");
    m_editTestResults->setReadOnly(true);
    m_editTestResults->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editTestResults->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_editTestResults->setFixedHeight(80); // 4 lines
    m_editTestResults->setVisible(false);
}

QLayout *DnsPage::setupBlockZonesLayout()
{
    m_labelBlockZones = ControlUtil::createLabel();

    m_btBlockZones = new HostZonesSelector();
    m_btBlockZones->setObjectName("btBlockZones");
    m_btBlockZones->setMask(ini().dnsBlockZones());

    connect(m_btBlockZones, &HostZonesSelector::maskChanged, this, &DnsPage::onBlockZonesEdited);

    return ControlUtil::createHLayoutByWidgets(
            { m_labelBlockZones, m_btBlockZones, /*stretch*/ nullptr }, /*margin=*/0);
}

void DnsPage::setupForwarderErrorWarning()
{
    m_labelForwarderError = ControlUtil::createLabel();

    m_forwarderErrorWarning = ControlUtil::createWarning(m_labelForwarderError);

    // Only with the Service
    if (auto dnsManager = Fort::dnsManager()) {
        connect(dnsManager, &DnsManager::statusChanged, this,
                &DnsPage::updateForwarderErrorWarning);
        connect(dnsManager, &DnsManager::statusChanged, this, &DnsPage::updateTestResults);
    }
}

void DnsPage::onBlockZonesEdited()
{
    ini().setDnsBlockZones(m_btBlockZones->mask());
    ctrl()->setIniEdited();
}

// Of the saved options
void DnsPage::updateForwarderErrorWarning()
{
    const DnsForwarderStatus status = forwarderStatus();

    m_labelForwarderError->setText(forwarderWarningText(status));
    m_forwarderErrorWarning->setVisible(status.isError());
}

void DnsPage::updateMixedServersWarning(const QStringList &servers)
{
    m_mixedServersWarning->setVisible(DnsHttpsServer::isMixedServers(servers));
}

void DnsPage::testServers()
{
    delete m_serversTest;

    m_serversTest = dnsManager()->createServersTest(ini().dnsServers(), this);

    connect(m_serversTest, &DnsServersTest::resultReady, this, &DnsPage::updateTestResults);

    m_serversTest->start();

    updateTestResults();

    m_editTestResults->setVisible(true);
}

void DnsPage::updateTestResults()
{
    if (!m_serversTest)
        return;

    QStringList lines = m_serversTest->resultLines(&serverResultText, adaptersServersText());

    const QString systemText = systemQueriesText(forwarderStatus());
    if (!systemText.isEmpty()) {
        lines.append(tr("System's DNS queries") + ": " + systemText);
    }

    m_editTestResults->setPlainText(lines.join('\n'));
}

// Only with the Service
DnsForwarderStatus DnsPage::forwarderStatus()
{
    auto dnsManager = Fort::dnsManager();

    return dnsManager ? dnsManager->status() : DnsForwarderStatus();
}

// Of the started forwarder
QString DnsPage::systemQueriesText(const DnsForwarderStatus &status)
{
    if (status.isReceiving()) {
        return tr("Sent to the DNS Forwarder");
    }

    switch (status.status) {
    case DnsForwarderStatus::StatusChecking:
        return tr("Testing...");
    case DnsForwarderStatus::StatusNrptError:
    case DnsForwarderStatus::StatusQueriesNotReceived:
        return tr("Not sent to the DNS Forwarder");
    default:
        return {};
    }
}

// The Dnscache asks the adapters' DNS servers, while the forwarder doesn't receive its queries:
// the blocked ports cut it
QString DnsPage::forwarderWarningText(const DnsForwarderStatus &status)
{
    const QString errorText = forwarderErrorText(status);
    if (status.isReceiving())
        return errorText;

    return tr("%1; the names aren't resolved while the ports 53 and 853 are blocked for other "
              "programs")
            .arg(errorText);
}

QString DnsPage::forwarderErrorText(const DnsForwarderStatus &status)
{
    if (status.isReceiving()) {
        return receivingErrorText(status);
    }

    switch (status.status) {
    case DnsForwarderStatus::StatusNrptError:
        return queriesNotSentText(
                tr("the rule of the Name Resolution Policy Table can't be added"));
    case DnsForwarderStatus::StatusQueriesNotReceived:
        return queriesNotSentText(queriesNotReceivedCause());
    default:
        return notStartedErrorText(status);
    }
}

// The errors of the forwarder not started
QString DnsPage::notStartedErrorText(const DnsForwarderStatus &status)
{
    switch (status.status) {
    case DnsForwarderStatus::StatusMixedServers:
        return tr("The DNS Forwarder isn't started: the saved upstream DNS servers mix protocols");
    case DnsForwarderStatus::StatusInvalidServers:
        return tr("The DNS Forwarder isn't started: the saved upstream DNS servers are invalid");
    case DnsForwarderStatus::StatusUnsupportedServers:
        return tr("The DNS Forwarder isn't started: this Windows version doesn't support DNS over "
                  "HTTP/3 of the saved upstream DNS servers");
    case DnsForwarderStatus::StatusListenError:
        return tr("The DNS Forwarder isn't started: can't listen on the port 53: %1")
                .arg(status.errorMessage);
    default:
        return {};
    }
}

// The errors of the forwarder receiving the system's queries
QString DnsPage::receivingErrorText(const DnsForwarderStatus &status)
{
    switch (status.status) {
    case DnsForwarderStatus::StatusNoAdaptersServers:
        return noAdaptersServersText();
    case DnsForwarderStatus::StatusZonesError:
        return tr("The DNS Forwarder doesn't match the Hosts Zones' names or matches the outdated "
                  "ones: their database can't be opened or written: %1")
                .arg(status.errorMessage);
    case DnsForwarderStatus::StatusBlockZonesError:
        return blockZonesErrorText(status.errorMessage);
    case DnsForwarderStatus::StatusBlockZonesNotUpdated:
        return tr("The DNS Forwarder doesn't block the names of the enabled Block Zones not "
                  "updated yet: update them in the Zones window");
    case DnsForwarderStatus::StatusProxyDnsNoServers:
        return tr("The DNS Forwarder sends the Programs' DNS queries directly, not through their "
                  "Proxies: set the upstream DNS servers' addresses (plain DNS)");
    case DnsForwarderStatus::StatusProxyDnsNoEvents:
        return tr("The DNS Forwarder sends the Programs' DNS queries directly, not through their "
                  "Proxies: the DNS Client's events (ETW) aren't received");
    default:
        return {};
    }
}

QString DnsPage::noAdaptersServersText()
{
    const QString text = tr("The DNS Forwarder doesn't resolve the names: the network adapters "
                            "have only the loopback DNS servers, so set the upstream DNS servers");

    if (DnsManager::isNrptRuleIgnored())
        return text;

    return tr("%1, or redirect the system's DNS queries by the NRPT rule and set the adapters' "
              "other DNS servers")
            .arg(text);
}

// The cache file being rewritten by the Zone's download has no error message
QString DnsPage::blockZonesErrorText(const QString &errorMessage)
{
    const QString text = tr("The DNS Forwarder doesn't resolve the names: the names of the enabled "
                            "Block Zones aren't loaded");
    if (errorMessage.isEmpty())
        return text;

    return text + ": " + errorMessage;
}

QString DnsPage::queriesNotSentText(const QString &cause)
{
    return tr("The system's DNS queries aren't sent to the DNS Forwarder: %1").arg(cause);
}

// Of the saved option, as the Service's one
QString DnsPage::queriesNotReceivedCause()
{
    const bool redirectByNrpt = Fort::ini().dnsRedirectByNrpt();

    // The adapters' DNS servers are set to it instead, so the upstream ones are needed
    if (redirectByNrpt && DnsManager::isNrptRuleIgnored()) {
        return nrptRuleIgnoredText();
    }

    const QString cause = redirectByNrpt
            ? tr("the rule of the Name Resolution Policy Table is overridden, e.g. by the Group "
                 "Policy's rules")
            : tr("the network adapters' DNS servers aren't set to 127.0.0.1 and ::1");

    return tr("%1, or the connections to the port 53 of the loopback are blocked, e.g. by a VPN's "
              "DNS leak protection")
            .arg(cause);
}

QString DnsPage::nrptRuleIgnoredText()
{
    return tr("Windows 7 ignores the rule of the Name Resolution Policy Table, so set the "
              "network adapters' DNS servers to 127.0.0.1 and the upstream DNS servers here");
}

QString DnsPage::serverResultText(const DnsServerResult &result)
{
    switch (result.status) {
    case DnsServerResult::StatusAnswered:
        return serverAnsweredText(result);
    case DnsServerResult::StatusFailed:
        return tr("Error: %1").arg(result.error);
    default:
        return serverStatusText(result);
    }
}

QString DnsPage::serverStatusText(const DnsServerResult &result)
{
    switch (result.status) {
    case DnsServerResult::StatusNone:
        return tr("Testing...");
    case DnsServerResult::StatusTimeout:
        return tr("Timeout");
    case DnsServerResult::StatusLoop:
        return tr("Loop: the server is the DNS Forwarder itself");
    case DnsServerResult::StatusInvalid:
        return tr("Invalid server");
    case DnsServerResult::StatusMixed:
        return mixedServersText();
    case DnsServerResult::StatusUnsupported:
        return tr("This Windows version doesn't support DNS over HTTP/3");
    default:
        return {};
    }
}

QString DnsPage::serverAnsweredText(const DnsServerResult &result)
{
    const QString timeText = tr("%1 ms").arg(result.msecs);

    return result.isNoError() ? timeText : DnsUtil::rcodeText(result.rcode) + ", " + timeText;
}

QString DnsPage::adaptersServersText()
{
    return tr("Adapters' DNS servers");
}

QString DnsPage::mixedServersText()
{
    return tr("Servers of different protocols can't be mixed");
}
