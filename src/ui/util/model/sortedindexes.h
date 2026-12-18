#ifndef SORTEDINDEXES_H
#define SORTEDINDEXES_H

#include <QVector>

#include <algorithm>
#include <numeric>

/* The items' indexes by the rows sorted by the less(index, otherIndex) */
class SortedIndexes
{
public:
    int size() const { return m_indexes.size(); }

    int at(int row) const { return m_indexes[row]; }

    const QVector<int> &indexes() const { return m_indexes; }

    void clear() { m_indexes.clear(); }

    template<typename Less>
    void sort(int count, Less less)
    {
        m_indexes.resize(count);
        std::iota(m_indexes.begin(), m_indexes.end(), 0);

        std::sort(m_indexes.begin(), m_indexes.end(), less);
    }

    /* The row to insert the index at, after the equal ones */
    template<typename Less>
    int insertRow(int index, Less less) const
    {
        const auto it = std::upper_bound(m_indexes.cbegin(), m_indexes.cend(), index, less);

        return int(it - m_indexes.cbegin());
    }

    void insert(int row, int index);

    bool isRowIn(int row, int index, int count) const;

    /* The first row of the adjacent ones up to the last row, with the indexes in the range */
    int runFirstRow(int lastRow, int index, int count) const;

    void removeRows(int firstRow, int lastRow);

    /* Shift the indexes from the inserted range of the items */
    void shiftInserted(int index, int count);

    /* Shift the indexes after the removed range of the items */
    void shiftRemoved(int index, int count);

private:
    QVector<int> m_indexes;
};

#endif // SORTEDINDEXES_H
