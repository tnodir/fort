#ifndef TREEVIEW_H
#define TREEVIEW_H

#include <QTreeView>

class TreeView : public QTreeView
{
    Q_OBJECT

public:
    explicit TreeView(QWidget *parent = nullptr);

    QMenu *menu() const { return m_menu; }
    void setMenu(QMenu *menu) { m_menu = menu; }

    void setModel(QAbstractItemModel *model) override;

    // The selected rows' and the current row's first column, in the tree's order
    QModelIndexList selectedRows() const;

    void setupItemDelegate();

signals:
    void currentIndexChanged(const QModelIndex &index);

protected:
    void selectionChanged(
            const QItemSelection &selected, const QItemSelection &deselected) override;
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;

    void contextMenuEvent(QContextMenuEvent *event) override;

    // The lines at the columns' ends and the row's bottom, as QTableView's grid
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option,
            const QModelIndex &index) const override;

private:
    QMenu *m_menu = nullptr;
};

#endif // TREEVIEW_H
