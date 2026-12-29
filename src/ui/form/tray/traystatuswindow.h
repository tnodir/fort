#ifndef TRAYSTATUSWINDOW_H
#define TRAYSTATUSWINDOW_H

#include <QTimer>

#include <form/controls/tooltipwidget.h>

QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QGridLayout)
QT_FORWARD_DECLARE_CLASS(QLabel)

class NotifyIcon;

// The firewall's state, shown on hover over the tray icon instead of its tooltip
class TrayStatusWindow : public ToolTipWidget
{
    Q_OBJECT

public:
    explicit TrayStatusWindow(NotifyIcon *notifyIcon, QWidget *parent = nullptr);

public slots:
    void showPopupLater();
    void hidePopupLater();

    void hidePopup();

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private slots:
    void showPopup();

private:
    enum StatusRow : qint8 {
        RowFilter = 0,
        RowDriver,
        RowScenario,
        RowFilterMode,
        RowBlockTraffic,
        RowSnoozeAlerts,
        RowMyIp,
        RowCount,
    };

    void setupUi();
    void setupRows(QGridLayout *layout);
    void setupTimers();
    void setupNotifyIcon();
    void setupMyIpFetcher();

    void updateState();
    void updateScenario();
    void updateMyIp();
    void onMyIpFetched();
    void updatePlacement();

    void setRowVisible(StatusRow row, bool visible);
    void setRow(StatusRow row, const QString &name, const QString &value, const QString &iconPath);
    void setMyIpRow();

private:
    NotifyIcon *m_notifyIcon = nullptr;

    QLabel *m_labelTitle = nullptr;
    QFrame *m_separatorMyIp = nullptr;
    QLabel *m_nameLabels[RowCount] = { nullptr };
    QLabel *m_iconLabels[RowCount] = { nullptr };
    QLabel *m_valueLabels[RowCount] = { nullptr };

    QTimer m_showTimer;
    QTimer m_hideTimer;
};

#endif // TRAYSTATUSWINDOW_H
