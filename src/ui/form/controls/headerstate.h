#ifndef HEADERSTATE_H
#define HEADERSTATE_H

#include <QList>
#include <QStringList>
#include <QVariant>

QT_FORWARD_DECLARE_CLASS(QHeaderView)

struct HeaderColumn
{
    bool hidden = false;

    int width = 0; // 0: not resizable by the user

    QString id; // by TableItemModel::ColumnIdRole
};

// A header's columns by their permanent names: a column's adding, removing or moving in the model
// keeps the others' settings, unlike QHeaderView::saveState()
class HeaderState
{
public:
    bool isEmpty() const { return m_columns.isEmpty(); }

    const QList<HeaderColumn> &columns() const { return m_columns; }

    void applyTo(QHeaderView *header) const;

    QString toJson() const;

    static HeaderState fromJson(const QString &text);
    static HeaderState fromHeader(const QHeaderView *header);

    // COMPAT: v3.22.9: By QHeaderView::saveState()
    static HeaderState fromOldHeader(
            const QHeaderView *header, const QString &name, int version, const QByteArray &data);

private:
    static HeaderState fromQtState(const QByteArray &data, const QStringList &columnIds);

    QVariantMap toVariant() const;
    static HeaderState fromVariant(const QVariantMap &map);

    void applyOrder(QHeaderView *header, const QStringList &columnIds) const;
    void applyColumns(QHeaderView *header, const QStringList &columnIds) const;
    void applySort(QHeaderView *header, const QStringList &columnIds) const;

private:
    bool m_stretchLast = false;
    bool m_moved = false; // by the user: else the columns keep the model's order

    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    QString m_sortColumn; // empty: not sortable

    QList<HeaderColumn> m_columns; // by their positions
};

#endif // HEADERSTATE_H
