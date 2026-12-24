#include "tableitemmodel.h"

#include <util/triggertimer.h>

namespace {

bool isDisplayChanged(const QList<int> &roles)
{
    return roles.isEmpty() || roles.contains(Qt::DisplayRole);
}

}

TableItemModel::TableItemModel(QObject *parent) : QAbstractItemModel(parent) { }

QModelIndex TableItemModel::index(int row, int column, const QModelIndex &parent) const
{
    return hasIndex(row, column, parent) ? createIndex(row, column) : QModelIndex();
}

QModelIndex TableItemModel::parent(const QModelIndex & /*child*/) const
{
    return {};
}

bool TableItemModel::hasChildren(const QModelIndex &parent) const
{
    return rowCount(parent) > 0;
}

Qt::ItemFlags TableItemModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    return Qt::ItemIsSelectable | flagHasChildren(index) | flagIsUserCheckable(index)
            | flagIsEnabled(index);
}

Qt::ItemFlags TableItemModel::flagHasChildren(const QModelIndex & /*index*/) const
{
    return Qt::ItemNeverHasChildren;
}

Qt::ItemFlags TableItemModel::flagIsUserCheckable(const QModelIndex & /*index*/) const
{
    return Qt::NoItemFlags;
}

Qt::ItemFlags TableItemModel::flagIsEnabled(const QModelIndex & /*index*/) const
{
    return Qt::ItemIsEnabled;
}

void TableItemModel::connectColumnChanged(
        int column, const QObject *context, const std::function<void()> &handler)
{
    connect(this, &TableItemModel::modelReset, context, handler);
    connect(this, &TableItemModel::dataChanged, context,
            [=](const QModelIndex &topLeft, const QModelIndex & /*bottomRight*/,
                    const QList<int> &roles) {
                if (topLeft.column() == column && isDisplayChanged(roles)) {
                    handler();
                }
            });
}

void TableItemModel::resetLater()
{
    if (!m_resetTimer) {
        m_resetTimer = new TriggerTimer(this);

        connect(m_resetTimer, &QTimer::timeout, this, &TableItemModel::reset);
    }

    m_resetTimer->startTrigger();
}

void TableItemModel::cancelResetLater()
{
    if (m_resetTimer) {
        m_resetTimer->stop();
    }
}

void TableItemModel::reset()
{
    beginResetModel();
    invalidateRowCache();
    endResetModel();
}

void TableItemModel::refreshLater()
{
    if (!m_refreshTimer) {
        m_refreshTimer = new TriggerTimer(this);

        connect(m_refreshTimer, &QTimer::timeout, this, &TableItemModel::refresh);
    }

    m_refreshTimer->startTrigger();
}

void TableItemModel::refresh()
{
    invalidateRowCache();

    emitColumnsChanged(0, columnCount() - 1);
}

void TableItemModel::refreshTexts()
{
    emit headerDataChanged(Qt::Horizontal, 0, columnCount() - 1);

    refresh();
}

void TableItemModel::invalidateRowCache() const
{
    tableRow().invalidate();
}

void TableItemModel::updateRowCache(int row) const
{
    if (tableRow().isValid(row))
        return;

    if (row >= 0) {
        QVariantHash vars;
        fillQueryVarsForRow(vars, row);

        if (!updateTableRow(vars, row)) {
            row = -1;
        }
    }

    tableRow().row = row;
}

void TableItemModel::emitColumnsChanged(int first, int last, const QList<int> &roles)
{
    const int rowCount = this->rowCount();
    if (rowCount <= 0)
        return;

    emit dataChanged(index(0, first), index(rowCount - 1, last), roles);
}

void TableItemModel::fillQueryVars(QVariantHash & /*vars*/) const { }

void TableItemModel::fillQueryVarsForRow(QVariantHash & /*vars*/, int /*row*/) const { }
