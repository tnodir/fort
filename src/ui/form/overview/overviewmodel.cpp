#include "overviewmodel.h"

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/zone.h>
#include <dns/dnsmanager.h>
#include <driver/drivermanager.h>
#include <form/opt/pages/dnspage.h>
#include <fortglobal.h>
#include <util/dateutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

void addDriverItem(QVector<ProblemItem> &items)
{
    const auto driverManager = Fort::driverManager();

    const bool isError = driverManager->isDeviceError();
    if (driverManager->isDeviceOpened() && !isError)
        return;

    items.append({
            .type = ProblemItem::TypeDriver,
            .severity = ProblemItem::SeverityError,
            .text = isError ? OverviewModel::tr("Driver: %1").arg(driverManager->errorMessage())
                            : OverviewModel::tr("The driver isn't installed"),
    });
}

void addFilterItem(QVector<ProblemItem> &items)
{
    if (conf().filterEnabled())
        return;

    items.append({
            .type = ProblemItem::TypeFilter,
            .severity = ProblemItem::SeverityError,
            .text = OverviewModel::tr("The filter is disabled"),
    });
}

void addDnsItem(QVector<ProblemItem> &items)
{
    const DnsForwarderStatus status = DnsPage::forwarderStatus();
    if (!status.isError())
        return;

    items.append({
            .type = ProblemItem::TypeDns,
            .text = DnsPage::forwarderWarningText(status),
    });
}

QString zoneText(const Zone &zone)
{
    if (zone.lastSuccess.isNull()) {
        return OverviewModel::tr("The Zone \"%1\" has never been updated").arg(zone.zoneName);
    }

    return OverviewModel::tr("The Zone \"%1\" hasn't been updated since %2")
            .arg(zone.zoneName, DateUtil::localeDateTime(zone.lastSuccess));
}

void addZoneItems(QVector<ProblemItem> &items)
{
    confZoneManager()->walkZones([&](const Zone &zone) {
        if (zone.enabled && zone.isUpdateFailed()) {
            items.append({
                    .type = ProblemItem::TypeZone,
                    .zoneId = quint8(zone.zoneId),
                    .text = zoneText(zone),
            });
        }
        return true;
    });
}

// The same programs as the tray alerts of
void addAlertsItem(QVector<ProblemItem> &items)
{
    const int count = confAppManager()->alertedAppIds(/*onlyAsked=*/true).size();
    if (count == 0)
        return;

    items.append({
            .type = ProblemItem::TypeAlerts,
            .text = OverviewModel::tr("Programs with alerts: %1").arg(count),
    });
}

}

OverviewModel::OverviewModel(QObject *parent) : TableItemModel(parent) { }

void OverviewModel::initialize()
{
    setupDriverManager();
    setupConfManager();
    setupDnsManager();
    setupZoneManager();
    setupAppManager();

    reset();
}

int OverviewModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

int OverviewModel::columnCount(const QModelIndex & /*parent*/) const
{
    return 1;
}

QVariant OverviewModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const ProblemItem &item = itemAt(index.row());

    switch (role) {
    // Label
    case Qt::DisplayRole:
        return item.text;

    // The long text is wrapped as a rich one only
    case Qt::ToolTipRole:
        return QString("<qt>" + item.text.toHtmlEscaped() + "</qt>");

    // Icon
    case Qt::DecorationRole:
        return IconCache::icon((item.severity == ProblemItem::SeverityError) ? ":/icons/cancel.png"
                                                                             : ":/icons/error.png");
    }

    return {};
}

void OverviewModel::reset()
{
    QVector<ProblemItem> items;

    addDriverItem(items);
    addFilterItem(items);
    addDnsItem(items);
    addZoneItems(items);
    addAlertsItem(items);

    // Without changes the model isn't reset, so the current row stays
    if (items == m_items)
        return;

    beginResetModel();
    m_items = items;
    invalidateRowCache();
    endResetModel();
}

bool OverviewModel::updateTableRow(const QVariantHash & /*vars*/, int /*row*/) const
{
    return true;
}

void OverviewModel::setupDriverManager()
{
    auto driverManager = Fort::driverManager();

    connect(driverManager, &DriverManager::errorCodeChanged, this, &OverviewModel::resetLater);
    connect(driverManager, &DriverManager::isDeviceOpenedChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupConfManager()
{
    connect(confManager(), &ConfManager::confChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupDnsManager()
{
    // Only with the Service
    auto dnsManager = Fort::dnsManager();
    if (!dnsManager)
        return;

    connect(dnsManager, &DnsManager::statusChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupZoneManager()
{
    auto confZoneManager = Fort::confZoneManager();

    connect(confZoneManager, &ConfZoneManager::zoneAdded, this, &OverviewModel::resetLater);
    connect(confZoneManager, &ConfZoneManager::zoneRemoved, this, &OverviewModel::resetLater);
    connect(confZoneManager, &ConfZoneManager::zoneUpdated, this, &OverviewModel::resetLater);
}

void OverviewModel::setupAppManager()
{
    auto confAppManager = Fort::confAppManager();

    connect(confAppManager, &ConfAppManager::appAlerted, this, &OverviewModel::resetLater);
    connect(confAppManager, &ConfAppManager::appsChanged, this, &OverviewModel::resetLater);
    connect(confAppManager, &ConfAppManager::appUpdated, this, &OverviewModel::resetLater);
}
