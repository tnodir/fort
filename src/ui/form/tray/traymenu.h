#ifndef TRAYMENU_H
#define TRAYMENU_H

#include <form/controls/clickablemenu.h>
#include <form/form_types.h>

#include "trayicon_types.h"

class TrayMenu : public ClickableMenu
{
    Q_OBJECT

public:
    explicit TrayMenu(QWidget *parent = nullptr);

    QMenu *optionsMenu() const { return m_optionsMenu; }
    QMenu *statisticsMenu() const { return m_statisticsMenu; }
    QAction *filterEnabledAction() const { return m_filterEnabledAction; }
    QAction *snoozeAlertsAction() const { return m_snoozeAlertsAction; }
    QMenu *blockTrafficMenu() const { return m_blockTrafficMenu; }
    QMenu *filterModeMenu() const { return m_filterModeMenu; }
    QAction *quitAction() const { return m_quitAction; }

    QAction *actionByType(tray::ActionType actionType) const;

    void setPopupPos(const QPoint &pos) { m_popupPos = pos; }

    static QString snoozeAlertsIconPath(bool snoozed);

public slots:
    void retranslateUi();

    void popupAt(const QPoint &pos);
    void hideLater();

    void updateMenu(bool onlyFlags = false);

protected slots:
    void saveTrayFlags();

    void onShowWindowAction();
    void switchGraphWindow();

    void switchTrayFlag(bool checked);

    void switchTrayGroupFlag(bool checked);
    void switchTrayRuleFlag(bool checked);

private:
    void setupConnections();

    void retranslateProxyMenu();

    void setupUi();
    void setupTopActions();
    void setupOptionsMenu();
    void setupStatisticsMenu();
    void setupGraphsMenu();
    void setupBottomActions();

    QMenu *addSelectMenu();
    QMenu *addSelectMenu(const QList<const char *> &iniKeys, const QStringList &iconPaths);
    QAction *addMenuPopupAction(QMenu *menu, tray::ActionType actionType);
    QList<QAction *> addFlagActions(int count, const char *member, const char *modifierIniKey);
    QList<QAction *> addGraphActions();

    bool isEditEnabled() const;

    void updateMenuFlags();
    void updateGroupFlagActions();
    void updateRuleActions();
    void updateProxyActions();
    void updateGraphActions();

    void selectTrayFlag(QMenu *menu, QAction *action);
    void confirmSaveTrayFlags(const QString &question);

    void updateActionHotKeys();

    void addHotKey(QAction *action, const char *iniKey);
    void updateHotKeys();

    void onWindowVisibilityChanged(WindowCode code, bool isVisible);

private:
    QPoint m_popupPos; // of the menus' popup by a click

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
};

#endif // TRAYMENU_H
