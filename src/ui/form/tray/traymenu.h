#ifndef TRAYMENU_H
#define TRAYMENU_H

#include <functional>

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

    QAction *windowAction(WindowCode code) const;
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

    QAction *addWindowAction(QMenu *menu, WindowCode code);
    void addWindowActions(QMenu *menu, std::initializer_list<WindowCode> codes);
    void retranslateWindowActions();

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
    void updateScenarioActions();
    void updateGraphActions();

    void selectTrayFlag(QMenu *menu, QAction *action);
    void confirmSwitchTrayFlag(const QAction *action);
    void confirmSaveTrayFlags(const QString &question);
    void confirmTrayChange(const QString &question, const std::function<void()> &onConfirmed,
            bool isRequired = false);

    void selectScenario(const QAction *action);

    void onWindowVisibilityChanged(WindowCode code, bool isVisible);

private:
    QPoint m_popupPos; // of the menus' popup by a click

    QAction *m_programsOrAlertAction = nullptr;
    QMenu *m_optionsMenu = nullptr;
    QMenu *m_statisticsMenu = nullptr;
    QMenu *m_graphsMenu = nullptr;
    QAction *m_filterEnabledAction = nullptr;
    QAction *m_snoozeAlertsAction = nullptr;
    QAction *m_blockTrafficMenuAction = nullptr;
    QMenu *m_blockTrafficMenu = nullptr;
    QAction *m_filterModeMenuAction = nullptr;
    QMenu *m_filterModeMenu = nullptr;
    QMenu *m_proxyMenu = nullptr;
    QAction *m_proxyAllProgramsAction = nullptr;
    QMenu *m_scenarioMenu = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_trayMenuAction = nullptr;
    QList<QAction *> m_windowActions;
    QList<QAction *> m_groupFlagActions;
    QList<QAction *> m_ruleActions;
    QList<QAction *> m_graphActions;
};

#endif // TRAYMENU_H
