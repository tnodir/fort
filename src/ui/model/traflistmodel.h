#ifndef TRAFLISTMODEL_H
#define TRAFLISTMODEL_H

#include <stat/statapp.h>
#include <stat/trafbytes.h>
#include <util/model/tableitemmodel.h>

#include "traflistcolumn.h"
#include "trafunittype.h"

struct TrafficRow : TableRow, TrafTimeBytes
{
};

class TrafListModel : public TableItemModel
{
    Q_OBJECT

public:
    explicit TrafListModel(QObject *parent = nullptr);

    TrafUnitType::TrafUnit unit() const { return m_unitType.unit(); }
    void setUnit(TrafUnitType::TrafUnit v);

    TrafUnitType::TrafType type() const { return m_unitType.type(); }
    void setType(TrafUnitType::TrafType v);

    const StatApp &app() const { return m_app; }
    void setApp(const StatApp &app);

    bool hasApp() const { return app().appId > 0; }

    qint32 minTrafTime() const { return m_minTrafTime; }
    qint32 maxTrafTime() const { return m_maxTrafTime; }

    bool isEmpty() const { return minTrafTime() == 0; }

    void initialize();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    static QString columnName(TrafListColumn column);

    const TrafficRow &trafficRowAt(int row) const;

    // The periods of the rows from the row: zero traffic of the ones without it
    QVector<TrafTimeBytes> trafficPeriods(int row, int count) const;

    int rowByTime(qint32 trafTime, TrafUnitType::TrafType type) const;

public slots:
    void reset() override;

protected:
    void invalidateRowCache() const override;
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_trafRow; }

    void fillQueryVarsForRow(QVariantHash & /*vars*/, int /*row*/) const override { }

    qint32 getTrafTime(int row) const;
    int getTrafRow(qint32 trafTime) const;

    static qint32 getTrafCount(TrafUnitType::TrafType type, qint32 minTrafTime, qint32 maxTrafTime);
    static qint32 getMaxTrafTime(TrafUnitType::TrafType type);

private:
    QVariant headerDataDecoration(int section) const;

    QVariant dataDisplay(const QModelIndex &index) const;

private:
    TrafUnitType m_unitType;

    StatApp m_app = { .appId = -1 };

    qint32 m_minTrafTime = 0;
    qint32 m_maxTrafTime = 0;
    qint32 m_trafCount = 0;

    mutable TrafficRow m_trafRow;
};

#endif // TRAFLISTMODEL_H
