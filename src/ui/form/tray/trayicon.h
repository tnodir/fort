#ifndef TRAYICON_H
#define TRAYICON_H

#include <form/form_types.h>
#include <util/notifyicon.h>

#include "trayicon_types.h"

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QTimer)

class IniUser;
class TrayController;

class TrayIcon : public NotifyIcon
{
    Q_OBJECT

public:
    explicit TrayIcon(QObject *parent = nullptr);

    QString stateIconPath() const { return m_stateIconPath; }

    QMenu *menu() const { return m_menu; }
    QMenu *optionsMenu() const { return m_optionsMenu; }
    QMenu *statisticsMenu() const { return m_statisticsMenu; }
    QAction *filterEnabledAction() const { return m_filterEnabledAction; }
    QAction *snoozeAlertsAction() const { return m_snoozeAlertsAction; }
    QMenu *blockTrafficMenu() const { return m_blockTrafficMenu; }
    QMenu *filterModeMenu() const { return m_filterModeMenu; }
    QAction *quitAction() const { return m_quitAction; }

    TrayController *ctrl() const { return m_ctrl; }

    static tray::ActionType clickEventActionType(IniUser &iniUser, tray::ClickType clickType);
    static void setClickEventActionType(
            IniUser &iniUser, tray::ClickType clickType, tray::ActionType actionType);
    static void resetClickEventActionType(IniUser &iniUser, tray::ClickType clickType);

    static QString snoozeAlertsIconPath(bool snoozed);

signals:
    void stateIconPathChanged(const QString &iconPath);

public slots:
    void updateTrayIcon(bool alerted = false);

    void showTrayMessage(const QString &message, tray::MessageType type = tray::MessageOptions);

    void showTrayMenu(const QPoint &pos);
    void hideTrayMenuLater();

    void updateTrayMenu(bool onlyFlags = false);

    void processMouseClick(Qt::MouseButton button, Qt::KeyboardModifiers modifiers);

protected slots:
    void onTrayActivated(NotifyIcon::ActivationReason reason, const QPoint &pos);

    void onTrayMessageClicked();

    void onAppAlerted(bool alerted = true);
    void onPendingConnChanged();

    void showProgramsOrAlertWindow();

    void saveTrayFlags();

    void onShowWindowAction();
    void switchGraphWindow();

    void switchTrayFlag(bool checked);

    void switchTrayGroupFlag(bool checked);
    void switchTrayRuleFlag(bool checked);

private:
    void setStateIconPath(const QString &v);

    void setupController();

    void retranslateUi();
    void retranslateProxyMenu();

    void setupUi();
    void setupTrayMenu();
    void setupTrayMenuTopActions();
    void setupTrayMenuOptions();
    void setupTrayMenuStatistics();
    void setupTrayMenuGraphs();
    void setupTrayMenuBottomActions();

    QMenu *addSelectMenu();
    QMenu *addSelectMenu(const QList<const char *> &iniKeys, const QStringList &iconPaths);
    QAction *addMenuPopupAction(QMenu *menu, tray::ActionType actionType);
    QList<QAction *> addFlagActions(int count, const char *member, const char *modifierIniKey);
    QList<QAction *> addGraphActions();

    bool isEditEnabled() const;

    void updateTrayMenuFlags();
    void updateGroupFlagActions();
    void updateRuleActions();
    void updateProxyActions();
    void updateGraphActions();

    void selectTrayFlag(QMenu *menu, QAction *action);
    void confirmSaveTrayFlags(const QString &question);

    void sendAlertMessage();
    void updateAlertTimer();

    void setupAlertTimer();
    void removeAlertTimer();

    void updateTrayIconShape();

    QIcon getTrayIcon() const;

    void updateActionHotKeys();

    void addHotKey(QAction *action, const char *iniKey);
    void updateHotKeys();

    void updateClickActions();

    QAction *clickAction(tray::ClickType clickType) const;
    QAction *clickActionFromIni(tray::ClickType clickType) const;
    QAction *clickActionByType(tray::ActionType actionType) const;

    void onMouseClicked(tray::ClickType clickType, bool menuShown = false);
    void onTrayActivatedByTrigger();
    void onTrayActivatedByClick(tray::ClickType clickType);

    void onWindowVisibilityChanged(WindowCode code, bool isVisible);

private:
    bool m_trayTriggered : 1 = false;
    bool m_driverFiltering : 1 = false;
    bool m_alerted : 1 = false;
    bool m_animatedAlert : 1 = false;

    tray::MessageType m_lastTrayMessageType = tray::MessageOptions;

    qint64 m_lastPendingConnId = 0;

    QPoint m_menuPos; // of the menus' popup by a click

    QString m_stateIconPath;
    QString m_trayIconPath;

    TrayController *m_ctrl = nullptr;

    QMenu *m_menu = nullptr;
    QAction *m_mainAction = nullptr;
    QAction *m_programsAction = nullptr;
    QAction *m_programsOrAlertAction = nullptr;
    QMenu *m_optionsMenu = nullptr;
    QAction *m_optionsAction = nullptr;
    QAction *m_rulesAction = nullptr;
    QAction *m_zonesAction = nullptr;
    QAction *m_groupsAction = nullptr;
    QAction *m_speedLimitsAction = nullptr;
    QAction *m_proxiesAction = nullptr;
    QAction *m_timePeriodsAction = nullptr;
    QAction *m_servicesAction = nullptr;
    QMenu *m_statisticsMenu = nullptr;
    QAction *m_trafficAction = nullptr;
    QAction *m_activityAction = nullptr;
    QAction *m_connectionsAction = nullptr;
    QAction *m_filterSimAction = nullptr;
    QMenu *m_graphsMenu = nullptr;
    QAction *m_graphAction = nullptr;
    QAction *m_graphsAction = nullptr;
    QAction *m_filterEnabledAction = nullptr;
    QAction *m_snoozeAlertsAction = nullptr;
    QAction *m_blockTrafficMenuAction = nullptr;
    QMenu *m_blockTrafficMenu = nullptr;
    QAction *m_filterModeMenuAction = nullptr;
    QMenu *m_filterModeMenu = nullptr;
    QMenu *m_proxyMenu = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_trayMenuAction = nullptr;
    QList<QAction *> m_groupFlagActions;
    QList<QAction *> m_ruleActions;
    QList<QAction *> m_graphActions;
    QVector<const char *> m_actionIniKeys;

    QAction *m_clickActions[tray::ClickTypeCount] = { nullptr };

    QTimer *m_alertTimer = nullptr;
};

#endif // TRAYICON_H
