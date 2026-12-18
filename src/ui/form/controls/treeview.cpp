#include "treeview.h"

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QMenu>
#include <QPainter>
#include <QStyle>

#include <algorithm>

#include <manager/windowmanager.h>
#include <util/model/tableitemmodel.h>

#include "treeitemdelegate.h"

namespace {

// The rows from the top to the index
QVector<int> treeRowsOf(QModelIndex index)
{
    QVector<int> rows;

    for (; index.isValid(); index = index.parent()) {
        rows.prepend(index.row());
    }

    return rows;
}

}

TreeView::TreeView(QWidget *parent) : QTreeView(parent)
{
    setTabKeyNavigation(false);
    setUniformRowHeights(true);
    setAnimated(true);
    setIconSize(WindowManager::listIconSize());
}

void TreeView::setModel(QAbstractItemModel *model)
{
    QTreeView::setModel(model);

    connect(model, &QAbstractItemModel::modelReset, this,
            [&] { emit currentIndexChanged(currentIndex()); });
}

QModelIndexList TreeView::selectedRows() const
{
    auto indexes = selectionModel()->selectedRows();

    const QModelIndex index = currentIndex().siblingAtColumn(0);
    if (index.isValid() && !indexes.contains(index)) {
        indexes.append(index);
    }

    std::sort(indexes.begin(), indexes.end(), [](const QModelIndex &a, const QModelIndex &b) {
        return treeRowsOf(a) < treeRowsOf(b);
    });

    return indexes;
}

void TreeView::setupItemDelegate()
{
    auto tid = new TreeItemDelegate(this);

    setItemDelegateForColumn(0, tid);
}

void TreeView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTreeView::selectionChanged(selected, deselected);

    if (selected.isEmpty())
        return;

    if (!currentIndex().isValid()) {
        setCurrentIndex(selected.indexes().first());
    }
}

void TreeView::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTreeView::currentChanged(current, previous);

    emit currentIndexChanged(current);
}

void TreeView::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_menu) {
        m_menu->popup(event->globalPos());
    }
}

void TreeView::drawRow(
        QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QTreeView::drawRow(painter, option, index);

    const int gridHint = style()->styleHint(QStyle::SH_Table_GridLineColor, &option, this);

    const bool rightToLeft = isRightToLeft();
    const int top = option.rect.top();
    const int bottom = option.rect.bottom();
    const int columnCount = header()->count();

    painter->save();
    painter->setPen(QColor::fromRgba(static_cast<QRgb>(gridHint)));

    for (int column = 0; column < columnCount; ++column) {
        if (isColumnHidden(column))
            continue;

        const int left = columnViewportPosition(column);
        const int right = left + columnWidth(column) - 1;
        const int x = rightToLeft ? left : right;

        painter->drawLine(left, bottom, right, bottom);
        painter->drawLine(x, top, x, bottom);
    }

    painter->restore();
}
