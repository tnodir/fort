#include "maintoolbar.h"

#include <QMenu>
#include <QToolButton>

#include <form/controls/actioncheckbox.h>
#include <form/controls/headerbuttons.h>
#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "mainmenubar.h"
#include "mainwindow.h"
#include "panelsmenu.h"

using namespace Fort;

MainToolBar::MainToolBar(MainWindow *mainWindow, MainMenuBar *menuBar) : QToolBar(mainWindow)
{
    setupUi(mainWindow, menuBar);
}

void MainToolBar::setLocked(bool locked)
{
    m_panelsMenu->setEnabled(!locked);
}

void MainToolBar::setupUi(MainWindow *mainWindow, MainMenuBar *menuBar)
{
    const auto trayMenu = windowManager()->trayIcon()->menu();

    setMovable(false);
    setIconSize(QSize(16, 16));

    addCheckBox(trayMenu->filterEnabledAction());
    addAction(trayMenu->snoozeAlertsAction());

    addMenu(trayMenu->blockTrafficMenu());
    addMenu(trayMenu->filterModeMenu());

    addSeparator();

    addAction(mainWindow->lockAction());
    addAction(mainWindow->unlockAction());

    addAction(menuBar->installationAction());
    addAction(menuBar->setupWizardAction());
    addMenu(menuBar->backupMenu());

    auto headerButtons = new HeaderButtons();
    headerButtons->setSeparatorVisible(true);
    addWidget(headerButtons);

    m_panelsMenu = new PanelsMenu(this);
    addMenu(m_panelsMenu);
}

void MainToolBar::addCheckBox(QAction *action)
{
    auto c = new ActionCheckBox(action);

    // Its hot key works in the Main window
    c->addAction(action);

    // As the tool bar's buttons
    c->setFocusPolicy(Qt::NoFocus);

    addWidget(c);
}

void MainToolBar::addMenu(QMenu *menu)
{
    const auto a = menu->menuAction();

    addAction(a);

    auto button = qobject_cast<QToolButton *>(widgetForAction(a));
    button->setPopupMode(QToolButton::InstantPopup);
}
