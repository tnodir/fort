#include "setupdnspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <conf/zone.h>
#include <dns/dnsmanager.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <form/opt/pages/dnspage.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/windowmanager.h>
#include <model/zonelistmodel.h>
#include <model/zonesourcewrapper.h>
#include <task/taskmanager.h>

using namespace Fort;

namespace {

struct Blocklist
{
    ZoneSourceWrapper::SourceId sourceId;
    const char *hint;
};

constexpr Blocklist blocklists[] = {
    { ZoneSourceWrapper::SourceOisdBig,
            QT_TRANSLATE_NOOP("SetupDnsPage", "Ads, trackers and malware.") },
    { ZoneSourceWrapper::SourceStevenBlackHosts,
            QT_TRANSLATE_NOOP(
                    "SetupDnsPage", "Ads and malware. OISD Big already has most of its names.") },
    { ZoneSourceWrapper::SourceHaGeZiMicrosoft,
            QT_TRANSLATE_NOOP("SetupDnsPage", "Telemetry and ads of Windows and Office.") },
    { ZoneSourceWrapper::SourceOisdNsfwSmall,
            QT_TRANSLATE_NOOP("SetupDnsPage", "Popular adult sites.") },
    { ZoneSourceWrapper::SourceSinfoniettaGambling,
            QT_TRANSLATE_NOOP("SetupDnsPage", "Gambling sites.") },
};

ZoneSourceWrapper blocklistSource(const Blocklist &blocklist)
{
    return ZoneSourceWrapper(zoneListModel()->zoneSourceById(blocklist.sourceId));
}

// The Zones of the source's own URL
QList<Zone> blocklistZones(const QString &sourceCode)
{
    QList<Zone> list;

    confZoneManager()->walkZones([&](const Zone &zone) {
        if (zone.sourceCode == sourceCode && !zone.customUrl) {
            list.append(zone);
        }
        return true;
    });

    return list;
}

quint32 zonesMask(const QList<Zone> &zones)
{
    quint32 mask = 0;

    for (const Zone &zone : zones) {
        mask |= Zone::zoneBit(zone.zoneId);
    }

    return mask;
}

bool isBlocklistUsed(const QString &sourceCode)
{
    const quint32 blockZones = Fort::ini().dnsBlockZones();

    for (const Zone &zone : blocklistZones(sourceCode)) {
        if (zone.enabled && (blockZones & Zone::zoneBit(zone.zoneId)) != 0)
            return true;
    }

    return false;
}

bool addBlocklistZone(Zone &zone, const ZoneSourceWrapper &zoneSource)
{
    zone.zoneName = ZoneListModel::zoneSourceTitleById(zoneSource.id());
    zone.sourceCode = zoneSource.code();
    zone.url = zoneSource.url();
    zone.formData = zoneSource.formData();

    return confZoneManager()->addOrUpdateZone(zone);
}

// Returns the bit of the source's enabled Zone, 0 on an error
quint32 enableBlocklistZone(const ZoneSourceWrapper &zoneSource)
{
    Zone zone = blocklistZones(zoneSource.code()).value(0);

    const bool ok = (zone.zoneId == 0)
            ? addBlocklistZone(zone, zoneSource)
            : (zone.enabled || confZoneManager()->updateZoneEnabled(zone.zoneId, true));

    return ok ? Zone::zoneBit(zone.zoneId) : 0;
}

}

SetupDnsPage::SetupDnsPage(OptionsController *ctrl, QWidget *parent) : SetupBasePage(ctrl, parent)
{
    setupUi();
    setupController();
}

QString SetupDnsPage::title() const
{
    return tr("DNS");
}

QString SetupDnsPage::summaryText() const
{
    return tr("Fort Firewall can resolve the host names of the sites itself. It's needed to filter "
              "the programs' connections by the host names and to block the names of the Hosts "
              "Zones, e.g. of the ads.");
}

QString SetupDnsPage::descriptionText() const
{
    return tr("If you don't need it, leave it off.");
}

void SetupDnsPage::onAboutToSave()
{
    saveDnsFilterEnabled();
    saveServers();
    saveBlocklists();
}

void SetupDnsPage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    m_labelNoService->setText(
            tr("The DNS filter works only with Fort Firewall's Windows Service: install it first"));

    m_cbDnsFilterEnabled->setText(tr("Filter DNS"));
    m_labelServers->setText(tr("DNS provider:"));
    DnsPage::retranslateServersComboBox(m_comboServers);

    m_labelBlocklists->setText(tr("Block the names of the lists:"));

    for (int i = 0; i < m_cbBlocklists.size(); ++i) {
        m_cbBlocklists.at(i)->setText(ZoneListModel::zoneSourceTitleById(blocklists[i].sourceId));
    }

    m_labelNrptIgnored->setText(DnsPage::nrptRuleIgnoredText());
}

QStringList SetupDnsPage::hintTexts() const
{
    QStringList list = {
        tr("The programs resolving the names by DNS over HTTPS themselves, e.g. the browsers with "
           "Secure DNS, bypass it."),
        tr("The adapters' DNS servers are the ones of your network. The providers get the names by "
           "an encrypted connection."),
        tr("The checked lists are added to the Zones and downloaded on Finish, then updated by the "
           "Zones Downloader on a schedule."),
    };

    for (const Blocklist &blocklist : blocklists) {
        list.append(tr(blocklist.hint));
    }

    return list;
}

void SetupDnsPage::setupController()
{
    connect(ctrl(), &OptionsController::saved, this, &SetupDnsPage::onSaved);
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
    addWidgetWithHint(layout, serversRow, m_labelServers);
    layout->addWidget(nrptIgnoredWarning);
    layout->addWidget(ControlUtil::createHSeparator());

    // Blocklists: after the hints above
    setupBlocklists();
    layout->addWidget(m_blocklists);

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

void SetupDnsPage::setupBlocklists()
{
    m_labelBlocklists = ControlUtil::createLabel();

    auto layout = new QVBoxLayout();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    addWidgetWithHint(layout, m_labelBlocklists);

    for (const Blocklist &blocklist : blocklists) {
        auto checkBox = createBlocklistCheckBox(blocklistSource(blocklist).code());
        m_cbBlocklists.append(checkBox);

        addWidgetWithHint(layout, checkBox);
    }

    m_blocklists = ControlUtil::wrapToWidget(layout);
    m_blocklists->setEnabled(
            m_cbDnsFilterEnabled->isEnabled() && m_cbDnsFilterEnabled->isChecked());

    connect(m_cbDnsFilterEnabled, &QCheckBox::toggled, m_blocklists, &QWidget::setEnabled);
}

QCheckBox *SetupDnsPage::createBlocklistCheckBox(const QString &sourceCode)
{
    auto c = ControlUtil::createCheckBox();
    c->setObjectName("cbBlocklist_" + sourceCode);
    c->setChecked(isBlocklistUsed(sourceCode));

    connect(c, &QCheckBox::clicked, this, [&](bool checked) {
        if (checked) {
            emit blocklistChecked();
        }
    });

    return c;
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

void SetupDnsPage::saveBlocklists()
{
    m_addedBlockZones = 0;

    if (!m_blocklists->isEnabled())
        return;

    const quint32 savedBlockZones = Fort::ini().dnsBlockZones();
    const quint32 blockZones = editBlockZones(savedBlockZones);

    if (blockZones == savedBlockZones)
        return;

    ini().setDnsBlockZones(blockZones);
    ctrl()->setIniEdited();
}

quint32 SetupDnsPage::editBlockZones(quint32 blockZones)
{
    QStringList failedNames;

    for (int i = 0; i < m_cbBlocklists.size(); ++i) {
        const ZoneSourceWrapper zoneSource = blocklistSource(blocklists[i]);
        const bool checked = m_cbBlocklists.at(i)->isChecked();

        if (checked == isBlocklistUsed(zoneSource.code()))
            continue;

        if (!checked) {
            blockZones &= ~zonesMask(blocklistZones(zoneSource.code()));
            continue;
        }

        const quint32 zoneBit = enableBlocklistZone(zoneSource);
        if (zoneBit == 0) {
            failedNames.append(ZoneListModel::zoneSourceTitleById(zoneSource.id()));
        }

        m_addedBlockZones |= zoneBit;
    }

    if (!failedNames.isEmpty()) {
        windowManager()->showErrorBox(tr("Cannot add the Zones: %1").arg(failedNames.join(", ")));
    }

    return blockZones | m_addedBlockZones;
}

void SetupDnsPage::onSaved()
{
    if (m_addedBlockZones != 0) {
        taskManager()->runZonesTask(m_addedBlockZones);
    }
}
