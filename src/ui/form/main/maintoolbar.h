#ifndef MAINTOOLBAR_H
#define MAINTOOLBAR_H

#include <QToolBar>

class MainMenuBar;
class MainWindow;
class PanelsMenu;

class MainToolBar : public QToolBar
{
    Q_OBJECT

public:
    explicit MainToolBar(MainWindow *mainWindow, MainMenuBar *menuBar);

    // The Panels menu is disabled while the password is required
    void setLocked(bool locked);

private:
    void setupUi(MainWindow *mainWindow, MainMenuBar *menuBar);

    void addCheckBox(QAction *action);
    void addMenu(QMenu *menu);

private:
    PanelsMenu *m_panelsMenu = nullptr;
};

#endif // MAINTOOLBAR_H
