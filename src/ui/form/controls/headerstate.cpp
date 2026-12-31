#include "headerstate.h"

#include <QBitArray>
#include <QDataStream>
#include <QHash>
#include <QHeaderView>
#include <QStandardItemModel>

#include <algorithm>
#include <iterator>

#include <util/json/jsonutil.h>
#include <util/model/tableitemmodel.h>

namespace {

QStringList headerColumnIds(const QHeaderView *header)
{
    const auto model = header->model();
    const int count = header->count();

    QStringList list;
    list.reserve(count);

    for (int i = 0; i < count; ++i) {
        list << model->headerData(i, Qt::Horizontal, TableItemModel::ColumnIdRole).toString();
    }

    return list;
}

// A new column stays after its left neighbor
void insertNewSections(const QHeaderView *header, QList<int> &sections)
{
    int leftSection = -1;

    for (int i = 0; i < header->count(); ++i) {
        const int section = header->logicalIndex(i);
        if (!sections.contains(section)) {
            sections.insert(sections.indexOf(leftSection) + 1, section);
        }
        leftSection = section;
    }
}

// COMPAT: v3.22.9
struct OldHeader
{
    int version;
    const char *name;
};

inline constexpr OldHeader oldHeaders[] = {
    { 20, "appsHeader" },
    { 5, "rulesHeader" },
    { 3, "zonesHeader" },
    { 1, "groupsHeader" },
    { 2, "speedLimitsHeader" },
    { 2, "proxiesHeader" },
    { 1, "bindsHeader" },
    { 1, "timePeriodsHeader" },
    { 2, "scenariosHeader" },
    { 3, "servicesHeader" },
    { 1, "graphsHeader" },
    { 5, "header" }, // Activity
    { 8, "connListHeader" },
    { 2, "connsHeader" },
    { 1, "trafHeader" },
    { 1, "appListHeader" },
};

bool isOldHeader(const QString &name, int version)
{
    return std::any_of(std::begin(oldHeaders), std::end(oldHeaders),
            [&](const OldHeader &h) { return h.version == version && name == h.name; });
}

// By QHeaderViewPrivate::write(): QHeaderView adjusts a restored state to its model's columns
int oldStateColumnCount(const QByteArray &data, QDataStream::Version streamVersion)
{
    int marker, version, orientation, sortOrder, sortSection, length, count;
    bool sortShown;
    QList<int> visualIndexes, logicalIndexes;
    QBitArray hiddenSections;
    QHash<int, int> hiddenSizes;

    QDataStream stream(data);
    stream.setVersion(streamVersion);
    stream >> marker >> version >> orientation >> sortOrder >> sortSection >> sortShown;
    stream >> visualIndexes >> logicalIndexes >> hiddenSections >> hiddenSizes;
    stream >> length >> count;

    return (stream.status() == QDataStream::Ok) ? count : 0;
}

bool isOldStateOf(const QByteArray &data, int columnCount)
{
    // Qt 6.1 saved it by its own stream version
    return oldStateColumnCount(data, QDataStream::Qt_5_0) == columnCount
            || oldStateColumnCount(data, QDataStream::Qt_6_0) == columnCount;
}

QStringList oldHeaderColumnIds(const QHeaderView *header, const QString &name)
{
    if (name != "appsHeader") {
        return headerColumnIds(header);
    }

    // The Programs had no Publisher column, the Creation Time was before the Notes
    return { "Name", "Zones", "Filters", "Rule", "Groups", "Group", "SpeedLimits", "Proxy", "Bind",
        "Scheduled", "Action", "FilePath", "CreationTime", "Notes" };
}

}

void HeaderState::applyTo(QHeaderView *header) const
{
    if (isEmpty())
        return;

    const QStringList columnIds = headerColumnIds(header);

    // The last column's width is set without the stretching
    header->setStretchLastSection(false);

    if (m_moved && header->sectionsMovable()) {
        applyOrder(header, columnIds);
    }

    applyColumns(header, columnIds);

    header->setStretchLastSection(m_stretchLast);

    applySort(header, columnIds);
}

void HeaderState::applyOrder(QHeaderView *header, const QStringList &columnIds) const
{
    QList<int> sections;

    for (const auto &column : columns()) {
        const int section = columnIds.indexOf(column.id);
        if (section >= 0 && !sections.contains(section)) {
            sections.append(section);
        }
    }

    insertNewSections(header, sections);

    for (int i = 0; i < sections.size(); ++i) {
        header->moveSection(header->visualIndex(sections.at(i)), i);
    }
}

void HeaderState::applyColumns(QHeaderView *header, const QStringList &columnIds) const
{
    for (const auto &column : columns()) {
        const int section = columnIds.indexOf(column.id);
        if (section < 0)
            continue;

        header->setSectionHidden(section, column.hidden);

        if (column.width > 0 && header->sectionResizeMode(section) == QHeaderView::Interactive) {
            header->resizeSection(section, column.width);
        }
    }

    // The only shown columns may be removed from the model: the header's menu needs a visible one
    if (header->hiddenSectionCount() == header->count()) {
        header->setSectionHidden(header->logicalIndex(0), /*hide=*/false);
    }
}

void HeaderState::applySort(QHeaderView *header, const QStringList &columnIds) const
{
    const int section = columnIds.indexOf(m_sortColumn);

    if (section >= 0 && header->isSortIndicatorShown()) {
        header->setSortIndicator(section, m_sortOrder);
    }
}

QVariantMap HeaderState::toVariant() const
{
    QVariantList columnList;

    for (const auto &column : columns()) {
        QVariantMap map { { "id", column.id } };
        if (column.hidden) {
            map["hidden"] = true;
        }
        if (column.width > 0) {
            map["width"] = column.width;
        }
        columnList << map;
    }

    QVariantMap map { { "stretchLast", m_stretchLast }, { "columns", columnList } };

    if (m_moved) {
        map["moved"] = true;
    }

    if (!m_sortColumn.isEmpty()) {
        map["sortDesc"] = (m_sortOrder == Qt::DescendingOrder);
        map["sortColumn"] = m_sortColumn;
    }

    return map;
}

HeaderState HeaderState::fromVariant(const QVariantMap &map)
{
    HeaderState state;

    state.m_stretchLast = map["stretchLast"].toBool();
    state.m_moved = map["moved"].toBool();
    state.m_sortOrder = map["sortDesc"].toBool() ? Qt::DescendingOrder : Qt::AscendingOrder;
    state.m_sortColumn = map["sortColumn"].toString();

    const QVariantList columnList = map["columns"].toList();
    for (const QVariant &v : columnList) {
        const QVariantMap columnMap = v.toMap();

        state.m_columns.append({
                .hidden = columnMap["hidden"].toBool(),
                .width = columnMap["width"].toInt(),
                .id = columnMap["id"].toString(),
        });
    }

    return state;
}

QString HeaderState::toJson() const
{
    return JsonUtil::variantToJsonText(toVariant());
}

HeaderState HeaderState::fromJson(const QString &text)
{
    QString errorString;

    return fromVariant(JsonUtil::jsonToVariant(text.toUtf8(), errorString).toMap());
}

HeaderState HeaderState::fromHeader(const QHeaderView *header)
{
    return fromQtState(header->saveState(), headerColumnIds(header));
}

HeaderState HeaderState::fromOldHeader(
        const QHeaderView *header, const QString &name, int version, const QByteArray &data)
{
    const QStringList columnIds = oldHeaderColumnIds(header, name);

    if (!isOldHeader(name, version) || !isOldStateOf(data, columnIds.size()))
        return {};

    return fromQtState(data, columnIds);
}

HeaderState HeaderState::fromQtState(const QByteArray &data, const QStringList &columnIds)
{
    HeaderState state;

    // The view's header gives no widths of its hidden columns and of the stretched last one
    QStandardItemModel model(/*rows=*/0, columnIds.size());
    QHeaderView header(Qt::Horizontal);
    header.setModel(&model);

    if (!header.restoreState(data))
        return state;

    state.m_stretchLast = header.stretchLastSection();
    header.setStretchLastSection(false);

    state.m_moved = header.sectionsMoved();

    if (header.isSortIndicatorShown()) {
        state.m_sortOrder = header.sortIndicatorOrder();
        state.m_sortColumn = columnIds.value(header.sortIndicatorSection());
    }

    for (int i = 0; i < header.count(); ++i) {
        const int section = header.logicalIndex(i);
        const bool hidden = header.isSectionHidden(section);
        const bool resizable = (header.sectionResizeMode(section) == QHeaderView::Interactive);

        header.setSectionHidden(section, /*hide=*/false);

        state.m_columns.append({
                .hidden = hidden,
                .width = resizable ? header.sectionSize(section) : 0,
                .id = columnIds.at(section),
        });
    }

    return state;
}
