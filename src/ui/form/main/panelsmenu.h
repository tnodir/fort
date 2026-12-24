#ifndef PANELSMENU_H
#define PANELSMENU_H

#include <QMenu>

#include <form/form_types.h>

// The dockable windows, the docked ones are checked: docks and closes them
class PanelsMenu : public QMenu
{
    Q_OBJECT

public:
    explicit PanelsMenu(QWidget *parent = nullptr);

private:
    void retranslateUi();

    void setupUi();
    void addPanelAction(WindowCode code);

    void updateActions();

    void onActionTriggered(const QAction *action);
};

#endif // PANELSMENU_H
