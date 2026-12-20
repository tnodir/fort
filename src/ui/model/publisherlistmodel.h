#ifndef PUBLISHERLISTMODEL_H
#define PUBLISHERLISTMODEL_H

#include <sqlite/sqlite_types.h>

#include <conf/publisher.h>
#include <util/model/tablesqlmodel.h>

enum class PublisherListColumn : qint8 {
    Name = 0,
    Subject,
    Roots,
    Count,
};

struct PublisherRow : TableRow, public Publisher
{
    bool enabled = false;
};

// The trusted publishers
class PublisherListModel : public TableSqlModel
{
    Q_OBJECT

public:
    explicit PublisherListModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;

    const PublisherRow &publisherRowAt(int row) const;

    static QString columnName(const PublisherListColumn column);

    // The Programs win over the trusted publishers
    static QString listedProgramsText();

protected:
    Qt::ItemFlags flagIsUserCheckable(const QModelIndex &index) const override;

    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_publisherRow; }

    QString sqlBase() const override;

private:
    void setupConnections();

    QVariant dataDisplay(const QModelIndex &index) const;
    QVariant dataToolTip(const QModelIndex &index) const;
    QVariant dataCheckState(const QModelIndex &index) const;

private:
    mutable PublisherRow m_publisherRow;
};

#endif // PUBLISHERLISTMODEL_H
