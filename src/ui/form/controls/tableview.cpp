#include "tableview.h"

#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>

#include <algorithm>

#include <manager/windowmanager.h>
#include <util/guiutil.h>

namespace {

QChar cellSeparator(const QModelIndex &prevIndex, const QModelIndex &index)
{
    if (!prevIndex.isValid()) {
        return QChar();
    }

    return (prevIndex.row() != index.row()) ? '\n' : '\t';
}

QVector<qint64> sortedIds(QVector<qint64> ids)
{
    std::sort(ids.begin(), ids.end());
    return ids;
}

/* The whole rows, the adjacent ones by one range */
QItemSelection rowsSelection(
        const QAbstractItemModel *model, const QVector<TableSqlModel::IdRow> &idRows)
{
    const int lastColumn = model->columnCount() - 1;
    const int count = idRows.size();

    QItemSelection selection;

    for (int first = 0, next = 1; first < count; first = next++) {
        while (next < count && idRows[next].row == idRows[next - 1].row + 1) {
            ++next;
        }

        selection.append(QItemSelectionRange(model->index(idRows[first].row, 0),
                model->index(idRows[next - 1].row, lastColumn)));
    }

    return selection;
}

/* Make a row's cell current by the function, scrolling to it only vertically */
template<typename Func>
void keepHorizontalScroll(const QAbstractItemView *view, Func setCurrentRow)
{
    const auto scrollBar = view->horizontalScrollBar();
    const int scrollX = scrollBar->value();

    setCurrentRow();

    scrollBar->setValue(scrollX);
}

}

TableView::TableView(QWidget *parent) : QTableView(parent)
{
    setWordWrap(false);
    setTextElideMode(Qt::ElideMiddle);
    setAlternatingRowColors(true);
    setTabKeyNavigation(false);
    setIconSize(WindowManager::listIconSize());

    updateRowsHeight();

    connect(this, &QAbstractItemView::iconSizeChanged, this, &TableView::updateRowsHeight);
}

void TableView::setModel(QAbstractItemModel *model)
{
    QTableView::setModel(model);

    connect(model, &QAbstractItemModel::modelReset, this, &TableView::onModelReset);
}

int TableView::currentRow() const
{
    return currentIndex().row();
}

QVector<int> TableView::selectedRows() const
{
    QVector<int> rows;

    const auto selection = selectionModel()->selection();
    for (const auto &range : selection) {
        for (int row = range.top(); row <= range.bottom(); ++row) {
            rows.append(row);
        }
    }

    const int row = currentRow();
    if (row >= 0) {
        rows.append(row);
    }

    // The ranges may be of the same rows' different columns
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

QModelIndexList TableView::sortedSelectedIndexes() const
{
    auto indexes = selectedIndexes();
    std::sort(indexes.begin(), indexes.end());
    return indexes;
}

QString TableView::selectedText() const
{
    QString text;

    QModelIndex prevIndex;

    const auto indexes = sortedSelectedIndexes();
    for (const auto &index : indexes) {
        const QChar sep = cellSeparator(prevIndex, index);
        if (!sep.isNull()) {
            text.append(sep);
        }

        text.append(cellText(index).trimmed().replace('\n', '|'));

        prevIndex = index;
    }

    return text;
}

QString TableView::cellText(const QModelIndex &index) const
{
    const QString displayText = model()->data(index).toString();
    if (!displayText.isEmpty())
        return displayText;

    const QString tooltipText = model()->data(index, Qt::ToolTipRole).toString();
    return tooltipText;
}

int TableView::scrollOffset(int row) const
{
    return verticalScrollBar()->value() - rowScrollPos(row);
}

void TableView::setScrollOffset(int row, int offset)
{
    // Update the scroll bar's range
    doItemsLayout();

    verticalScrollBar()->setValue(rowScrollPos(row) + offset);
}

void TableView::setRowsHeight(int v)
{
    m_rowsHeight = v;

    updateRowsHeight();
}

void TableView::selectCell(int row, int column)
{
    // QTableView::selectRow() selects nothing in the right-to-left layout:
    // it looks for the column one pixel beyond the header's edge
    const auto index = model()->index(row, column);
    this->setCurrentIndex(index);
    this->scrollTo(index);
}

bool TableView::selectId(qint64 id)
{
    const auto sqlModel = qobject_cast<TableSqlModel *>(model());
    Q_ASSERT(sqlModel);

    const auto rows = sqlModel->rowsByIds({ id });
    if (rows.isEmpty())
        return false;

    selectCell(rows.first().row);

    return true;
}

void TableView::keepSelectionByIds()
{
    m_keptModel = qobject_cast<TableSqlModel *>(model());
    Q_ASSERT(m_keptModel);

    connect(m_keptModel, &QAbstractItemModel::dataChanged, this, &TableView::restoreSelection);
    connect(m_keptModel, &TableSqlModel::rowsLoaded, this, &TableView::restoreSelection);
    connect(m_keptModel, &TableSqlModel::idsChanged, this, &TableView::forgetSelection);

    connect(m_keptModel, &TableSqlModel::sortAboutToBeChanged, this, &TableView::saveSortOffset);
    connect(m_keptModel, &TableSqlModel::sortChanged, this, &TableView::restoreSortOffset);
    connect(m_keptModel, &TableSqlModel::rowsLoaded, this, &TableView::restoreSortOffset);

    // Scrolled by the user while loading: don't scroll back to the current row
    connect(verticalScrollBar(), &QAbstractSlider::actionTriggered, this,
            [&] { m_sortCurrentId = 0; });
}

void TableView::selectIdOnReset(qint64 id)
{
    m_keptIds = { id };
    m_keptCurrentId = id;
}

void TableView::setScrollToRestoredRow(bool v)
{
    m_scrollToRestoredRow = v;
    m_sortCurrentId = 0;
}

void TableView::saveTopRow()
{
    const int row = rowAt(0);

    m_topRowId = (row > 0) ? m_keptModel->idsByRows({ row }).value(0) : 0;

    if (m_topRowId != 0) {
        m_topRowOffset = scrollOffset(row);
    }
}

void TableView::restoreTopRow()
{
    if (m_topRowId == 0)
        return;

    const auto rows = m_keptModel->rowsByIds({ m_topRowId });

    m_topRowId = 0;

    if (!rows.isEmpty()) {
        setScrollOffset(rows.first().row, m_topRowOffset);
    }
}

void TableView::rememberSelection()
{
    if (!m_keptModel)
        return;

    const auto rows = selectedRows();
    const auto ids = m_keptModel->idsByRows(rows);

    m_keptIds = sortedIds(ids);
    m_keptCurrentId = ids.value(rows.indexOf(currentRow()));
    m_keptCurrentColumn = qMax(currentIndex().column(), 0);
}

void TableView::forgetSelection()
{
    m_keptIds.clear();
    m_keptCurrentId = 0;
    m_keptCurrentColumn = 0;
    m_sortCurrentId = 0;
}

void TableView::restoreSelection()
{
    // Nothing was selected, or the rows are loading yet
    if (m_keptIds.isEmpty() || m_keptModel->isLoadingRows())
        return;

    // The same rows are still selected
    if (sortedIds(m_keptModel->idsByRows(selectedRows())) == m_keptIds)
        return;

    const auto rows = m_keptModel->rowsByIds(m_keptIds);

    // The rows are gone: after a refresh the selection would stay on other rows
    // (of the previous order)
    if (rows.isEmpty()) {
        clearSelection();
        forgetSelection();
    } else {
        selectRowsByIds(rows, m_keptCurrentId);
    }
}

void TableView::selectRowsByIds(const QVector<TableSqlModel::IdRow> &idRows, qint64 currentId)
{
    const auto it = std::find_if(idRows.cbegin(), idRows.cend(),
            [&](const TableSqlModel::IdRow &idRow) { return idRow.id == currentId; });

    // The first row, when the current id is gone
    const int curRow = (it != idRows.cend()) ? it->row : idRows.first().row;

    const auto curIndex = model()->index(curRow, m_keptCurrentColumn);

    // The view scrolls to the new current cell
    const bool isAutoScroll = hasAutoScroll();
    setAutoScroll(isAutoScroll && m_scrollToRestoredRow);

    // Before the selection: else the view makes the first selected cell the current one
    keepHorizontalScroll(this,
            [&] { selectionModel()->setCurrentIndex(curIndex, QItemSelectionModel::NoUpdate); });

    setAutoScroll(isAutoScroll);

    selectionModel()->select(rowsSelection(model(), idRows), QItemSelectionModel::ClearAndSelect);

    // The selection's signals don't come when the same rows got other ids
    rememberSelection();
}

void TableView::saveSortOffset()
{
    // The current row isn't loaded yet after the previous sort
    if (m_sortCurrentId == m_keptCurrentId && m_keptModel->isLoadingRows())
        return;

    m_sortCurrentId = 0;

    const int row = currentRow();

    if (!m_scrollToRestoredRow && isRowVisible(row)) {
        m_sortCurrentId = m_keptCurrentId;
        m_sortOffset = scrollOffset(row);
    }
}

void TableView::restoreSortOffset()
{
    if (m_sortCurrentId == 0 || m_keptModel->isLoadingRows())
        return;

    // Else another row is selected while loading
    if (m_sortCurrentId == m_keptCurrentId) {
        setScrollOffset(currentRow(), m_sortOffset);
    }

    m_sortCurrentId = 0;
}

void TableView::onModelReset()
{
    selectResetRow();

    restoreSelection();

    emit currentIndexChanged(currentIndex());
}

void TableView::selectResetRow()
{
    const int row = qMin(m_resetRow, model()->rowCount() - 1);

    m_resetRow = -1;

    if (row >= 0) {
        keepHorizontalScroll(this, [&] { selectCell(row, m_keptCurrentColumn); });
    }
}

void TableView::copySelectedText()
{
    GuiUtil::setClipboardData(selectedText());
}

void TableView::changeEvent(QEvent *event)
{
    QTableView::changeEvent(event);

    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
        updateRowsHeight();
        break;
    default:
        break;
    }
}

void TableView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTableView::selectionChanged(selected, deselected);

    if (selected.isEmpty()) {
        // The current cell doesn't outlive the selection (e.g. a click below the rows)
        if (selectionModel()->selection().isEmpty()) {
            selectionModel()->clearCurrentIndex();
        }
    } else if (!currentIndex().isValid()) {
        // Not by the view's setCurrentIndex(): it selects only the current row
        selectionModel()->setCurrentIndex(
                selected.first().topLeft(), QItemSelectionModel::NoUpdate);
    }

    rememberSelection();
}

void TableView::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTableView::currentChanged(current, previous);

    rememberSelection();

    emit currentIndexChanged(current);
}

void TableView::focusInEvent(QFocusEvent *event)
{
    // Without a current cell the view makes the first one current, not selecting its row,
    // unless the focus is by the mouse
    const auto reason = currentIndex().isValid() ? event->reason() : Qt::MouseFocusReason;

    QFocusEvent focusEvent(event->type(), reason);
    QTableView::focusInEvent(&focusEvent);
}

void TableView::contextMenuEvent(QContextMenuEvent *event)
{
    if (menu()) {
        menu()->popup(event->globalPos());
    }
}

void TableView::keyPressEvent(QKeyEvent *event)
{
    if (event == QKeySequence::Copy) {
        copySelectedText();
        event->accept();
        return;
    }

    QAbstractItemView::keyPressEvent(event);
}

bool TableView::isRowVisible(int row) const
{
    if (row < 0)
        return false;

    const int y = rowViewportPosition(row);

    return y + rowHeight(row) > 0 && y < viewport()->height();
}

int TableView::rowScrollPos(int row) const
{
    if (verticalScrollMode() == QAbstractItemView::ScrollPerItem)
        return row;

    return verticalHeader()->sectionPosition(row);
}

void TableView::updateRowsHeight()
{
    const int rowsHeight = (m_rowsHeight > 0) ? m_rowsHeight : defaultRowsHeight();

    verticalHeader()->setDefaultSectionSize(rowsHeight);
}

int TableView::defaultRowsHeight() const
{
    // As QHeaderView's default section size, by the current font and icon size
    const auto header = verticalHeader();
    const auto style = header->style();

    const int margin = 2 * style->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
    const int contentHeight = qMax(fontMetrics().height(), iconSize().height()) + margin;
    const int styleHeight =
            style->pixelMetric(QStyle::PM_HeaderDefaultSectionSizeVertical, nullptr, header);

    return qMax(contentHeight, styleHeight);
}
