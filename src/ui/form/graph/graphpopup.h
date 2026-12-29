#ifndef GRAPHPOPUP_H
#define GRAPHPOPUP_H

#include <activity/activity_types.h>
#include <form/controls/tooltipwidget.h>

QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QGridLayout)
QT_FORWARD_DECLARE_CLASS(QLabel)

class GraphBaseWindow;

struct TrafBytes;

// The traffic of today and of the month, the fastest Programs and the public IP address of the
// graph's flag, shown on hover over the graph
class GraphPopup : public ToolTipWidget
{
    Q_OBJECT

public:
    explicit GraphPopup(GraphBaseWindow *graphWindow, const QList<ActivityAppSpeed> &apps);

    // The shown Programs: the top, then the ones gone from it
    const QList<ActivityAppSpeed> &apps() const { return m_apps; }

    void showPopup();

private slots:
    void updateTraffic();
    void updateTopApps();
    void updateMyIp();

    void updatePlacement();

private:
    struct Row
    {
        QLabel *iconLabel = nullptr;
        QLabel *nameLabel = nullptr;
        QLabel *inLabel = nullptr;
        QLabel *outLabel = nullptr;
    };

    void setupUi();
    void setupHeader(QGridLayout *layout);
    void setupRows(QGridLayout *layout);
    void setupMyIpRow(QGridLayout *layout);
    void setupRefresh();

    void updateStatRows();

    void fillAppRow(const Row &row, const ActivityAppSpeed &appSpeed, bool active);
    void setRowSpeeds(const Row &row, qint64 inBits, qint64 outBits);
    void updateOtherSpeed();

    void updateSize();
    void growSize();

    static Row createRow(QGridLayout *layout, int rowIndex, bool withIcon);
    static void setRowBytes(const Row &row, const TrafBytes &bytes);
    static void setRowValues(const Row &row, const QString &inText, const QString &outText);
    static void setRowVisible(const Row &row, bool visible);
    static void setRowEnabled(const Row &row, bool enabled);

private:
    qint64 m_topInBits = 0; // the sum of the top Programs' speeds
    qint64 m_topOutBits = 0;

    GraphBaseWindow *m_graphWindow = nullptr;

    QList<ActivityAppSpeed> m_apps;

    Row m_todayRow;
    Row m_monthRow;
    QFrame *m_statSeparator = nullptr;
    QList<Row> m_appRows;
    Row m_otherRow;

    QLabel *m_myIpFlag = nullptr; // only with the graph's flag
    QLabel *m_myIpText = nullptr;
};

#endif // GRAPHPOPUP_H
