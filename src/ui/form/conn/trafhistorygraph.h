#ifndef TRAFHISTORYGRAPH_H
#define TRAFHISTORYGRAPH_H

#include <form/traf/trafficbasegraph.h>
#include <util/triggertimer.h>

QT_FORWARD_DECLARE_CLASS(QLineEdit)

class TrafHistoryModel;

// The graph of the history's current row, of all the traffic by the filter without it
class TrafHistoryGraph : public TrafficBaseGraph
{
    Q_OBJECT

public:
    explicit TrafHistoryGraph(TrafHistoryModel *model, QWidget *parent = nullptr);

    // Reads the row's traffic anew, -1: no row
    void setCurrentRow(int row);

    void refreshTexts();

protected:
    void showEvent(QShowEvent *event) override;

    TrafUnitType::TrafType trafType() const override { return m_trafType; }
    TrafUnitType::TrafUnit trafUnit() const override;

    int periodCount() const override { return m_periods.size(); }
    QVector<TrafTimeBytes> trafficPeriods(int first, int count) const override;

private:
    void setupName();
    void setupModel();

    void updateName();

    void loadPeriods();

private:
    bool m_outdated = true;

    TrafUnitType::TrafType m_trafType = TrafUnitType::TrafHourly; // of the loaded periods

    int m_row = -1;

    TrafHistoryModel *m_model = nullptr;
    QLineEdit *m_lineName = nullptr;

    QVector<TrafTimeBytes> m_periods;

    TriggerTimer m_loadTimer;
};

#endif // TRAFHISTORYGRAPH_H
