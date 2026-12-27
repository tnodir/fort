#ifndef BINDLISTMODEL_H
#define BINDLISTMODEL_H

#include <functional>

#include <sqlite/sqlite_types.h>

#include <conf/bind.h>
#include <util/ioc/iocservice.h>
#include <util/model/tablesqlmodel.h>

enum class BindListColumn : qint8 {
    Name = 0,
    Adapter,
    Address,
    ModTime,
    Count,
};

struct BindRow : TableRow, public Bind
{
};

class BindListModel : public TableSqlModel, public IocService
{
    Q_OBJECT

public:
    explicit BindListModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    void setUp() override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const BindRow &bindRowAt(int row) const;

    // Adds the interfaces' items to a combo box or a menu
    void addBindItems(const std::function<void(const QString &name, int bindId)> &addItem) const;

    static QString columnName(const BindListColumn column);

protected:
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_bindRow; }

    bool updateBindRow(const QString &sql, const QVariantHash &vars, BindRow &bindRow) const;

    QString sqlBase() const override;

private:
    void refreshAddresses();

    QVariant dataDisplay(const QModelIndex &index) const;
    QVariant dataToolTip(const QModelIndex &index) const;
    QVariant dataDecoration(const QModelIndex &index) const;

    static QString adapterText(const BindRow &bindRow);

    // Written to the driver: empty - the Programs are blocked
    static QString addressText(const BindRow &bindRow);

private:
    mutable BindRow m_bindRow;
};

#endif // BINDLISTMODEL_H
