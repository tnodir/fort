#ifndef SCENARIOLISTMODEL_H
#define SCENARIOLISTMODEL_H

#include <sqlite/sqlite_types.h>

#include <conf/scenario.h>
#include <util/ioc/iocservice.h>
#include <util/model/tablesqlmodel.h>

enum class ScenarioListColumn : qint8 {
    Name = 0,
    BlockTraffic,
    FilterMode,
    DefaultProxy,
    Groups,
    ModTime,
    Count,
};

struct ScenarioRow : TableRow, public Scenario
{
    // By the flags
    bool proxyEnabled = false;
    qint8 blockTrafficIndex = 0;
    qint8 filterMode = 0;
};

class ScenarioListModel : public TableSqlModel, public IocService
{
    Q_OBJECT

public:
    explicit ScenarioListModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    void setUp() override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const ScenarioRow &scenarioRowAt(int row) const;

    // The name to show, empty while there is one Scenario only
    QString activeScenarioName() const;

    static QString columnName(const ScenarioListColumn column);

protected:
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_scenarioRow; }

    QString sqlBase() const override;

private:
    QVariant headerDataDisplay(int section, int role) const;
    QVariant headerDataDecoration(int section) const;

    QVariant dataDisplay(const QModelIndex &index) const;
    QVariant dataToolTip(const QModelIndex &index) const;
    QVariant dataDecoration(const QModelIndex &index) const;

    static QString defaultProxyText(const ScenarioRow &scenarioRow);

    bool isActiveScenario(const QModelIndex &index) const;

private:
    mutable ScenarioRow m_scenarioRow;
};

#endif // SCENARIOLISTMODEL_H
