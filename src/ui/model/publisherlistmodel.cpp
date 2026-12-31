#include "publisherlistmodel.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <appinfo/appinfo.h>
#include <conf/confmanager.h>
#include <conf/confpublishermanager.h>
#include <fortglobal.h>

using namespace Fort;

namespace {

// Permanent: the saved headers have them
inline constexpr const char *columnIds[] = {
    "Name",
    "Subject",
    "Roots",
};
static_assert(std::size(columnIds) == int(PublisherListColumn::Count));

}

PublisherListModel::PublisherListModel(QObject *parent) : TableSqlModel(parent)
{
    setupConnections();
}

SqliteDb *PublisherListModel::sqliteDb() const
{
    return confManager()->sqliteDb();
}

void PublisherListModel::setupConnections()
{
    connect(confManager(), &ConfManager::imported, this, &TableItemModel::reset);

    connect(confPublisherManager(), &ConfPublisherManager::publishersChanged, this,
            &TableItemModel::reset);
}

int PublisherListModel::columnCount(const QModelIndex & /*parent*/) const
{
    return int(PublisherListColumn::Count);
}

QVariant PublisherListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return columnName(PublisherListColumn(section));

    // Permanent name
    case ColumnIdRole:
        return columnIds[section];
    }

    return {};
}

QVariant PublisherListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    switch (role) {
    // Label
    case Qt::DisplayRole:
        return dataDisplay(index);

    case Qt::ToolTipRole:
        return dataToolTip(index);

    // Enabled
    case Qt::CheckStateRole:
        return dataCheckState(index);
    }

    return {};
}

QVariant PublisherListModel::dataDisplay(const QModelIndex &index) const
{
    const auto &publisherRow = publisherRowAt(index.row());
    if (publisherRow.isNull())
        return {};

    switch (PublisherListColumn(index.column())) {
    case PublisherListColumn::Name:
        return confPublisherManager()->publisherText(publisherRow);
    case PublisherListColumn::Subject:
        return publisherRow.subject;
    case PublisherListColumn::Roots:
        return publisherRow.roots.join(", ");
    default:
        return {};
    }
}

QVariant PublisherListModel::dataToolTip(const QModelIndex &index) const
{
    const auto &publisherRow = publisherRowAt(index.row());

    switch (PublisherListColumn(index.column())) {
    case PublisherListColumn::Name:
        // The isolated name doesn't set the text's direction
        return QString(QChar(0x2068) + dataDisplay(index).toString() + QChar(0x2069) + "\n\n"
                + listedProgramsText());
    case PublisherListColumn::Roots:
        return publisherRow.roots.join('\n');
    default:
        return dataDisplay(index);
    }
}

QVariant PublisherListModel::dataCheckState(const QModelIndex &index) const
{
    if (index.column() == 0) {
        const auto &publisherRow = publisherRowAt(index.row());
        return publisherRow.enabled ? Qt::Checked : Qt::Unchecked;
    }

    return {};
}

bool PublisherListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    Q_UNUSED(value);

    if (!index.isValid())
        return false;

    switch (role) {
    case Qt::CheckStateRole:
        const auto &publisherRow = publisherRowAt(index.row());
        return confPublisherManager()->updateTrustedPublisherEnabled(
                publisherRow.publisherId, !publisherRow.enabled);
    }

    return false;
}

Qt::ItemFlags PublisherListModel::flagIsUserCheckable(const QModelIndex &index) const
{
    return index.column() == 0 ? Qt::ItemIsUserCheckable : Qt::NoItemFlags;
}

const PublisherRow &PublisherListModel::publisherRowAt(int row) const
{
    updateRowCache(row);

    return m_publisherRow;
}

QString PublisherListModel::columnName(const PublisherListColumn column)
{
    const QStringList columnNames = {
        tr("Publisher"),
        tr("Subject"),
        tr("Root Certificates"),
    };

    return columnNames.value(int(column));
}

QString PublisherListModel::listedProgramsText()
{
    return tr("The programs already in the Programs list keep their action,\n"
              "the ones blocked automatically too.\n"
              "Remove such a program from the list to allow it by the trusted publisher.\n\n"
              "The trusted publisher's files are proxied by the Default Proxy for All Programs "
              "only:\n"
              "add a program or a wildcard with this publisher and its own proxy for another one.")
            + "\n\n"
            + tr("The new programs allowed by the publisher are added to the Programs list,\n"
                 "without showing the alert window.\n"
                 "They are asked in any filter mode, when the publisher is disabled or removed.")
            + "\n\n" + AppInfo::overwrittenFileText();
}

bool PublisherListModel::updateTableRow(const QVariantHash &vars, int /*row*/) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql()).vars(vars).prepareRow(stmt))
        return false;

    m_publisherRow.publisherId = stmt.columnUInt(0);
    m_publisherRow.enabled = stmt.columnBool(1);
    m_publisherRow.signer = stmt.columnText(2);
    m_publisherRow.name = stmt.columnText(3);
    m_publisherRow.subject = stmt.columnText(4);
    m_publisherRow.setRootsText(stmt.columnText(5));

    return true;
}

QString PublisherListModel::sqlBase() const
{
    return "SELECT"
           "    t.publisher_id,"
           "    t.enabled,"
           "    p.signer,"
           "    p.name,"
           "    p.subject,"
           "    p.roots"
           "  FROM trusted_publisher t"
           "    JOIN publisher p ON p.publisher_id = t.publisher_id";
}
