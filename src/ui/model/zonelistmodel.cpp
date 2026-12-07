#include "zonelistmodel.h"

#include <QJsonDocument>
#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/confzonemanager.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>
#include <util/json/jsonutil.h>

#include "zonesourcewrapper.h"
#include "zonetypewrapper.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("model.zoneList");

inline constexpr char sqlSelectZoneSources[] = "SELECT zone_id, source_code FROM zone;";

// The JSON list's items with their indexes as ids
template<class Wrapper>
QVariantList readJsonList(const QString &filePath, const char *title)
{
    QString errorString;
    const auto items = JsonUtil::fileToVariant(filePath, errorString).toList();
    if (!errorString.isEmpty()) {
        qCWarning(LC) << title << "JSON error:" << errorString;
    }

    QVariantList list;
    int index = 0;
    for (const auto &itemVar : items) {
        Wrapper item(itemVar);
        item.setId(index++);
        list.append(item.map());
    }

    return list;
}

}

ZoneListModel::ZoneListModel(QObject *parent) : TableSqlModel(parent) { }

SqliteDb *ZoneListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void ZoneListModel::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confZoneManager = Fort::dependency<ConfZoneManager>();

    setupZoneTypes();
    setupZoneSources();

    connect(confManager, &ConfManager::imported, this, &TableItemModel::reset);

    connect(confZoneManager, &ConfZoneManager::zoneAdded, this, &TableItemModel::reset);
    connect(confZoneManager, &ConfZoneManager::zoneRemoved, this, &TableItemModel::reset);
    connect(confZoneManager, &ConfZoneManager::zoneUpdated, this, &TableItemModel::refresh);
}

int ZoneListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return 5;
}

QVariant ZoneListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return headerDataDisplay(section);
    }

    return {};
}

QVariant ZoneListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return dataDisplay(index);

    // Enabled
    case Qt::CheckStateRole:
        return dataCheckState(index);
    }

    return {};
}

QVariant ZoneListModel::headerDataDisplay(int section) const
{
    switch (section) {
    case 0:
        return tr("Zone");
    case 1:
        return tr("Source");
    case 2:
        return tr("Addresses");
    case 3:
        return tr("Last Download");
    case 4:
        return tr("Last Success");
    }
    return {};
}

QVariant ZoneListModel::dataDisplay(const QModelIndex &index) const
{
    const int row = index.row();
    const int column = index.column();

    const auto &zoneRow = zoneRowAt(row);

    switch (column) {
    case 0:
        return QString("%1) %2").arg(QString::number(zoneRow.zoneId), zoneRow.zoneName);
    case 1: {
        const auto zoneSource = ZoneSourceWrapper(zoneSourceByCode(zoneRow.sourceCode));
        return zoneSourceTitleById(zoneSource.id());
    }
    case 2:
        return zoneRow.addressCount;
    case 3:
        return zoneRow.lastRun;
    case 4:
        return zoneRow.lastSuccess;
    }

    return {};
}

QVariant ZoneListModel::dataCheckState(const QModelIndex &index) const
{
    if (index.column() == 0) {
        const auto &zoneRow = zoneRowAt(index.row());
        return zoneRow.enabled ? Qt::Checked : Qt::Unchecked;
    }

    return {};
}

bool ZoneListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    Q_UNUSED(value);

    if (!index.isValid())
        return false;

    switch (role) {
    case Qt::CheckStateRole:
        const auto &zoneRow = zoneRowAt(index.row());
        return confZoneManager()->updateZoneEnabled(zoneRow.zoneId, !zoneRow.enabled);
    }

    return false;
}

Qt::ItemFlags ZoneListModel::flagIsUserCheckable(const QModelIndex &index) const
{
    return index.column() == 0 ? Qt::ItemIsUserCheckable : Qt::NoItemFlags;
}

const ZoneRow &ZoneListModel::zoneRowAt(int row) const
{
    updateRowCache(row);

    return m_zoneRow;
}

quint32 ZoneListModel::hostZonesMask() const
{
    quint32 zonesMask = 0;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectZoneSources).prepare(stmt))
        return 0;

    while (stmt.step() == SqliteStmt::StepRow) {
        if (isHostsSource(stmt.columnText(1))) {
            zonesMask |= Zone::zoneBit(stmt.columnInt(0));
        }
    }

    return zonesMask;
}

QVariant ZoneListModel::zoneTypeById(int typeId) const
{
    return zoneTypes().value(typeId);
}

QVariant ZoneListModel::zoneTypeByCode(const QString &typeCode) const
{
    const int typeId = ZoneTypeWrapper::idByCode(typeCode);
    return zoneTypeById(typeId);
}

QVariant ZoneListModel::zoneTypeBySourceCode(const QString &sourceCode) const
{
    const ZoneSourceWrapper zoneSource(zoneSourceByCode(sourceCode));
    return zoneTypeByCode(zoneSource.zoneType());
}

QVariant ZoneListModel::zoneSourceById(int sourceId) const
{
    return zoneSources().value(sourceId);
}

QVariant ZoneListModel::zoneSourceByCode(const QString &sourceCode) const
{
    const int sourceId = ZoneSourceWrapper::idByCode(sourceCode);
    return zoneSourceById(sourceId);
}

bool ZoneListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    return updateZoneRow(sql(), vars, m_zoneRow);
}

bool ZoneListModel::updateZoneRow(
        const QString &sql, const QVariantHash &vars, ZoneRow &zoneRow) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepareRow(stmt))
        return false;

    zoneRow.zoneId = stmt.columnInt(0);
    zoneRow.enabled = stmt.columnBool(1);
    zoneRow.customUrl = stmt.columnBool(2);
    zoneRow.zoneName = stmt.columnText(3);
    zoneRow.sourceCode = stmt.columnText(4);
    zoneRow.url = stmt.columnText(5);
    zoneRow.formData = stmt.columnText(6);
    zoneRow.jsonFilter = stmt.columnText(7);
    zoneRow.addressCount = stmt.columnInt(8);
    zoneRow.textInline = stmt.columnText(9);
    zoneRow.textChecksum = stmt.columnText(10);
    zoneRow.binChecksum = stmt.columnText(11);
    zoneRow.sourceModTime = stmt.columnDateTime(12);
    zoneRow.lastRun = stmt.columnDateTime(13);
    zoneRow.lastSuccess = stmt.columnDateTime(14);

    return true;
}

QString ZoneListModel::sqlBase() const
{
    return "SELECT"
           "    zone_id,"
           "    enabled,"
           "    custom_url,"
           "    name,"
           "    source_code,"
           "    url,"
           "    form_data,"
           "    json_filter,"
           "    address_count,"
           "    text_inline,"
           "    text_checksum,"
           "    bin_checksum,"
           "    source_modtime,"
           "    last_run,"
           "    last_success"
           "  FROM zone";
}

void ZoneListModel::setupZoneTypes()
{
    m_zoneTypes = readJsonList<ZoneTypeWrapper>(":/zone/types.json", "Zone Types:");
}

void ZoneListModel::setupZoneSources()
{
    m_zoneSources = readJsonList<ZoneSourceWrapper>(":/zone/sources.json", "Zone Sources:");
}

QString ZoneListModel::zoneSourceTitleById(const int sourceId)
{
    static const char *const sourceTitles[] = {
        QT_TR_NOOP("Addresses from Inline Text"),
        QT_TR_NOOP("Addresses from Local File"),
        QT_TR_NOOP("Addresses from Local JSON File"),
        QT_TR_NOOP("Hosts from Inline Text"),
        QT_TR_NOOP("Hosts from Local File"),
        QT_TR_NOOP("Hosts with Subdomains from Local File"),
        QT_TR_NOOP("Hosts with Subdomains from Hosts File"),
        QT_TR_NOOP("WindowsSpyBlocker"),
        QT_TR_NOOP("FireHOL Level-1"),
        QT_TR_NOOP("TAS-IX Addresses"),
        QT_TR_NOOP("NetAPI Honeypot Attackers"),
        QT_TR_NOOP("GitHub Meta"),
        QT_TR_NOOP("AWS IP Ranges"),
        QT_TR_NOOP("OISD Big"),
        QT_TR_NOOP("StevenBlack Hosts"),
    };

    if (sourceId >= 0 && sourceId < std::ssize(sourceTitles)) {
        return tr(sourceTitles[sourceId]);
    }

    return {};
}

bool ZoneListModel::isHostsSource(const QString &sourceCode) const
{
    const ZoneTypeWrapper zoneType(zoneTypeBySourceCode(sourceCode));

    return zoneType.isHosts();
}

bool ZoneListModel::isJsonSource(const QString &sourceCode) const
{
    const ZoneTypeWrapper zoneType(zoneTypeBySourceCode(sourceCode));

    return zoneType.isJson();
}
