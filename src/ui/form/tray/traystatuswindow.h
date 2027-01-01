#ifndef TRAYSTATUSWINDOW_H
#define TRAYSTATUSWINDOW_H

#include <QTimer>

#include <form/controls/tooltipwidget.h>

QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QLabel)

class FirewallStateView;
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
    void setupUi();
    void setupStateView();
    void setupTimers();
    void setupNotifyIcon();
    void setupMyIpFetcher();

    void updateState();
    void updateMyIp();
    void onMyIpFetched();
    void updatePlacement();

    void setMyIpRow();

private:
    int m_rowSnoozeAlerts = 0;
    int m_rowMyIp = 0;

    NotifyIcon *m_notifyIcon = nullptr;

    QLabel *m_labelTitle = nullptr;
    FirewallStateView *m_stateView = nullptr;
    QFrame *m_separatorMyIp = nullptr;

    QTimer m_showTimer;
    QTimer m_hideTimer;
};

#endif // TRAYSTATUSWINDOW_H
