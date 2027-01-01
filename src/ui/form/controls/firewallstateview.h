#ifndef FIREWALLSTATEVIEW_H
#define FIREWALLSTATEVIEW_H

#include <QFont>
#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QGridLayout)
QT_FORWARD_DECLARE_CLASS(QLabel)

// The firewall's state by rows: the name, the icon and the value
class FirewallStateView : public QWidget
{
    Q_OBJECT

public:
    explicit FirewallStateView(QWidget *parent = nullptr);

    void setNamesWeight(QFont::Weight weight);
    void setRowsSpacing(int spacing);

    // The owner's rows are added below the state's ones
    int addRow();
    QFrame *addSeparator();

    void setRow(int row, const QString &name, const QString &value, const QString &iconPath);

    void setRowVisible(int row, bool visible);

    void updateState();

    static QString enabledText(bool enabled);

private:
    enum StateRow : qint8 {
        RowFilter = 0,
        RowDriver,
        RowScenario,
        RowFilterMode,
        RowBlockTraffic,
        RowCount,
    };

    struct RowLabels
    {
        QLabel *name = nullptr;
        QLabel *icon = nullptr;
        QLabel *value = nullptr;
    };

    void setupUi();

    void updateDriver();
    void updateScenario();

private:
    QGridLayout *m_layout = nullptr;

    QList<RowLabels> m_rows;
};

#endif // FIREWALLSTATEVIEW_H
