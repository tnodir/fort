#ifndef TRAYICON_H
#define TRAYICON_H

#include <form/form_types.h>
#include <util/notifyicon.h>

#include "trayicon_types.h"
#include "traymenu.h"

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QTimer)

class IniUser;
class TrayController;

class TrayIcon : public NotifyIcon
{
    Q_OBJECT

public:
    explicit TrayIcon(QObject *parent = nullptr);

    QString stateIconPath() const { return m_stateIconPath; }

    TrayMenu *menu() const { return m_menu; }

    TrayController *ctrl() const { return m_ctrl; }

    static tray::ActionType clickEventActionType(IniUser &iniUser, tray::ClickType clickType);
    static void setClickEventActionType(
            IniUser &iniUser, tray::ClickType clickType, tray::ActionType actionType);
    static void resetClickEventActionType(IniUser &iniUser, tray::ClickType clickType);

signals:
    void stateIconPathChanged(const QString &iconPath);

public slots:
    void updateTrayIcon(bool alerted = false);

    void showTrayMessage(const QString &message, tray::MessageType type = tray::MessageOptions);

    void processMouseClick(Qt::MouseButton button, Qt::KeyboardModifiers modifiers);

protected slots:
    void onTrayActivated(NotifyIcon::ActivationReason reason, const QPoint &pos);

    void onTrayMessageClicked();

    void onConfChanged();

    void onAppAlerted(bool alerted = true);
    void onPendingConnChanged();

    void showProgramsOrAlertWindow();

private:
    void setStateIconPath(const QString &v);

    void setupController();

    void setupUi();

    void showNewPendingConn();

    // The programs' paused connections wait, while the Alert Program window is closed
    void updateConnPaused();

    bool isAlerted() const { return m_alerted || m_connPaused; }
    void setAlerted(bool alerted, bool connPaused);

    void sendAlertMessage();
    void updateAlertTimer();

    void setupAlertTimer();
    void removeAlertTimer();

    void updateTrayIconShape();

    QIcon getTrayIcon() const;

    void updateClickActions();

    QAction *clickAction(tray::ClickType clickType) const;
    QAction *clickActionFromIni(tray::ClickType clickType) const;

    void onMouseClicked(tray::ClickType clickType, bool menuShown = false);
    void onTrayActivatedByTrigger();
    void onTrayActivatedByClick(tray::ClickType clickType);

    void onWindowVisibilityChanged(WindowCode code, bool isVisible);

private:
    bool m_trayTriggered : 1 = false;
    bool m_driverFiltering : 1 = false;
    bool m_alerted : 1 = false; // the programs, till the Programs window is opened
    bool m_connPaused : 1 = false;
    bool m_animatedAlert : 1 = false;

    tray::MessageType m_lastTrayMessageType = tray::MessageOptions;

    qint64 m_lastPendingConnId = 0;

    QString m_stateIconPath;
    QString m_trayIconPath;

    TrayController *m_ctrl = nullptr;

    TrayMenu *m_menu = nullptr;

    QAction *m_clickActions[tray::ClickTypeCount] = { nullptr };

    QTimer *m_alertTimer = nullptr;
};

#endif // TRAYICON_H
