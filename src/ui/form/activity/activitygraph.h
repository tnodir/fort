#ifndef ACTIVITYGRAPH_H
#define ACTIVITYGRAPH_H

#include <QPersistentModelIndex>
#include <QWidget>

#include <form/graph/graphsecondtimer.h>

QT_FORWARD_DECLARE_CLASS(QHelpEvent)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)

class ActivityTreeModel;
class GraphPlot;
class GraphPoints;

// The live graph of the tree's current row, of all the flows without it
class ActivityGraph : public QWidget
{
    Q_OBJECT

public:
    explicit ActivityGraph(ActivityTreeModel *model, QWidget *parent = nullptr);

    void retranslateUi();

    void setCurrentIndex(const QModelIndex &index);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void setupUi();
    void setupPlot();

    void updateGraph();
    void updateName();
    void updatePeak(const GraphPoints &points);

    void showToolTip(QHelpEvent *event);

private:
    bool m_outdated = false;

    QPersistentModelIndex m_index;

    ActivityTreeModel *m_model = nullptr;
    QLineEdit *m_lineName = nullptr;
    QLabel *m_labelPeak = nullptr;
    GraphPlot *m_plot = nullptr;

    GraphSecondTimer m_updateTimer;
};

#endif // ACTIVITYGRAPH_H
