#include "sortedindexes.h"

void SortedIndexes::insert(int row, int index)
{
    m_indexes.insert(row, index);
}

bool SortedIndexes::isRowIn(int row, int index, int count) const
{
    const int i = m_indexes[row];

    return i >= index && i < index + count;
}

int SortedIndexes::runFirstRow(int lastRow, int index, int count) const
{
    int firstRow = lastRow;
    while (firstRow > 0 && isRowIn(firstRow - 1, index, count)) {
        --firstRow;
    }

    return firstRow;
}

void SortedIndexes::removeRows(int firstRow, int lastRow)
{
    m_indexes.remove(firstRow, lastRow - firstRow + 1);
}

void SortedIndexes::shiftInserted(int index, int count)
{
    for (int &i : m_indexes) {
        i += (i >= index) ? count : 0;
    }
}

void SortedIndexes::shiftRemoved(int index, int count)
{
    const int indexEnd = index + count;

    for (int &i : m_indexes) {
        i -= (i >= indexEnd) ? count : 0;
    }
}
