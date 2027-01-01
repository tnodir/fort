#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QChildEvent>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/logowidget.h>
#include <form/controls/tabbarmenubuttons.h>
#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/iconcache.h>

#include "mainmenubar.h"
#include "maintoolbar.h"
#include "paneldock.h"

using namespace Fort;

namespace {

inline constexpr int DOCKS_STATE_VERSION = 1;

struct DockWindow
{
    WindowCode code;
    QString (*iniGroup)();
};

// The saved docks are found by their windows' ini groups
inline constexpr DockWindow dockWindows[] = {
    { WindowPrograms, &IniUser::progWindowGroup },
    { WindowRules, &IniUser::ruleWindowGroup },
    { WindowZones, &IniUser::zoneWindowGroup },
    { WindowGroups, &IniUser::groupWindowGroup },
    { WindowSpeedLimits, &IniUser::speedLimitWindowGroup },
    { WindowProxies, &IniUser::proxyWindowGroup },
    { WindowBinds, &IniUser::bindWindowGroup },
    { WindowTimePeriods, &IniUser::timePeriodWindowGroup },
    { WindowScenarios, &IniUser::scenarioWindowGroup },
    { WindowPublishers, &IniUser::publisherWindowGroup },
    { WindowServices, &IniUser::serviceWindowGroup },
    { WindowOverview, &IniUser::overviewWindowGroup },
    { WindowActivity, &IniUser::activityWindowGroup },
    { WindowConnections, &IniUser::connWindowGroup },
    { WindowConnHistory, &IniUser::connHistoryWindowGroup },
    { WindowTraffic, &IniUser::statWindowGroup },
};

constexpr quint32 dockWindowsMask()
{
    quint32 mask = 0;
    for (const auto &dockWindow : dockWindows) {
        mask |= dockWindow.code;
    }
    return mask;
}

static_assert(dockWindowsMask() == WindowDockable, "dockWindows[] must list the WindowDockable");

WindowCode dockWindowCode(const QString &iniGroup)
{
    for (const auto &dockWindow : dockWindows) {
        if (dockWindow.iniGroup() == iniGroup) {
            return dockWindow.code;
        }
    }

    return WindowNone;
}

// The next tab's by Ctrl+Tab, the previous tab's by Ctrl+Shift+Tab; else 0
int tabStepByKey(const QKeyEvent *event)
{
    const auto modifiers = event->modifiers();
    const int key = event->key();

    if (modifiers == Qt::ControlModifier && key == Qt::Key_Tab)
        return 1;

    // Shift+Tab
    if (modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_Backtab)
        return -1;

    return 0;
}

}

MainWindow::MainWindow(QWidget *parent) : FormWindow(parent)
{
    setupUi();

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &MainWindow::retranslateUi);
    retranslateUi();

    setupFormWindow();

    connect(confManager(), &ConfManager::iniChanged, this, &MainWindow::updateLocked);
    connect(settings(), &FortSettings::passwordCheckedChanged, this, &MainWindow::updateLocked);
    updateLocked();

    // After the window is shown: the docked windows are shown in it
    QMetaObject::invokeMethod(this, &MainWindow::restoreDocks, Qt::QueuedConnection);
}

QString MainWindow::helpSection() const
{
    // The docked window's, which has the focus
    const auto dock = currentDock();

    return dock ? dock->formWindow()->helpSection() : "main-window";
}

QString MainWindow::iniGroup() const
{
    return IniUser::mainWindowGroup();
}

void MainWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    iniUser.setMainWindowDocks(dockGroups());
    iniUser.setMainWindowDocksState(m_dockHost->saveState(DOCKS_STATE_VERSION));

    confManager()->saveIniUser();
}

void MainWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(800, 600));
}

void MainWindow::onWindowClosed()
{
    windowManager()->closeDockedWindows();
}

bool MainWindow::checkAboutToClose()
{
    if (!iniUser().mainWindowAutoShowWindow())
        return true;

    auto windowManager = Fort::windowManager();
    auto trayIcon = windowManager->trayIcon();

    if (trayIcon->isVisible())
        return true;

    if (windowManager->isAppQuitting())
        return true;

    emit windowManager->requestQuit();

    return false;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // The dock host's tab bars are created by Qt for the tabified docks
    if (event->type() == QEvent::ChildPolished) {
        const auto tabBar = qobject_cast<QTabBar *>(static_cast<QChildEvent *>(event)->child());
        if (tabBar) {
            setupDockTabBar(tabBar);
        }
    }

    return FormWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    // Not by shortcuts: the user's hot key by the same keys takes precedence, not gets ambiguous
    if (switchDockTab(event)) {
        event->accept();
        return;
    }

    FormWindow::keyPressEvent(event);
}

QList<PanelDock *> MainWindow::docks() const
{
    QList<PanelDock *> list;

    // The removed docks are deleted later
    const auto docks = m_dockHost->findChildren<PanelDock *>(QString(), Qt::FindDirectChildrenOnly);
    for (PanelDock *dock : docks) {
        if (dock->formWindow()) {
            list.append(dock);
        }
    }

    return list;
}

PanelDock *MainWindow::currentDock() const
{
    const auto w = focusWidget();

    return w ? dockOf(w) : nullptr;
}

PanelDock *MainWindow::addDock(FormWindow *w)
{
    // As a tab of the current dock or of the last one
    const auto docks = this->docks();
    auto tabDock = currentDock();
    if (!tabDock && !docks.isEmpty()) {
        tabDock = docks.last();
    }

    auto dock = new PanelDock(w, m_dockHost);
    m_dockHost->addDockWidget(Qt::LeftDockWidgetArea, dock);

    if (tabDock) {
        m_dockHost->tabifyDockWidget(tabDock, dock);
    }

    updateHint();

    return dock;
}

void MainWindow::removeDock(PanelDock *dock)
{
    m_dockHost->removeDockWidget(dock);

    dock->takeFormWindow();
    dock->deleteLater();

    updateHint();
}

void MainWindow::setFocusToDock(PanelDock *dock)
{
    // The last focused one in the dock
    auto w = dock->focusWidget();
    const bool focusable = w && w->isEnabled() && w->isVisibleTo(dock);

    // The window itself is enough for its shortcuts and help
    if (!focusable) {
        w = dock->formWindow();
    }

    w->setFocus();
}

void MainWindow::resetDocksLayout()
{
    const auto docks = this->docks();
    if (docks.isEmpty())
        return;

    // The current tab stays current
    const auto shownDock = currentDock();
    const auto firstDock = docks.first();

    for (PanelDock *dock : docks) {
        m_dockHost->removeDockWidget(dock);
    }

    for (PanelDock *dock : docks) {
        m_dockHost->addDockWidget(Qt::LeftDockWidgetArea, dock);
        dock->show();

        if (dock != firstDock) {
            m_dockHost->tabifyDockWidget(firstDock, dock);
        }
    }

    if (shownDock) {
        shownDock->raise();
    }
}

QStringList MainWindow::dockGroups() const
{
    QStringList list;

    const auto docks = this->docks();
    for (PanelDock *dock : docks) {
        list.append(dock->objectName());
    }

    return list;
}

PanelDock *MainWindow::dockOf(const QWidget *w) const
{
    const auto docks = this->docks();
    for (PanelDock *dock : docks) {
        if (dock->isAncestorOf(w))
            return dock;
    }

    return nullptr;
}

PanelDock *MainWindow::dockAtTab(const QTabBar *tabBar, int index) const
{
    // Qt keeps the tab's dock widget as its data
    const auto dock = reinterpret_cast<PanelDock *>(tabBar->tabData(index).value<quintptr>());

    return docks().contains(dock) ? dock : nullptr;
}

bool MainWindow::hasDockTab(const QTabBar *tabBar, const PanelDock *dock) const
{
    if (!dock)
        return false;

    const int n = tabBar->count();
    for (int i = 0; i < n; ++i) {
        if (dockAtTab(tabBar, i) == dock)
            return true;
    }

    return false;
}

QTabBar *MainWindow::currentDockTabBar() const
{
    const auto w = focusWidget();
    const auto dock = currentDock();

    const auto tabBars = m_dockHost->findChildren<QTabBar *>(QString(), Qt::FindDirectChildrenOnly);
    for (QTabBar *tabBar : tabBars) {
        // Qt may keep the unused ones hidden
        if (!tabBar->isVisible() || !tabBar->isEnabled())
            continue;

        if (tabBar == w || hasDockTab(tabBar, dock))
            return tabBar;
    }

    return nullptr;
}

bool MainWindow::isShownWidget(const QWidget *w) const
{
    if (!w->isVisible())
        return false;

    // A tabified dock's other tabs aren't hidden: Qt moves them off the dock host, and a new dock's
    // contents may be laid out later
    const auto dock = dockOf(w);

    return !dock || !dock->visibleRegion().isEmpty();
}

bool MainWindow::switchDockTab(const QKeyEvent *event)
{
    const int step = tabStepByKey(event);
    if (step == 0)
        return false;

    auto tabBar = currentDockTabBar();
    if (!tabBar)
        return false;

    const int count = tabBar->count();
    const int index = (tabBar->currentIndex() + step + count) % count;

    auto dock = dockAtTab(tabBar, index);
    if (!dock)
        return false;

    tabBar->setCurrentIndex(index);

    setFocusToDock(dock);

    return true;
}

void MainWindow::restoreDocks()
{
    if (!isVisible())
        return;

    // The window shown on request stays current, with its focus
    const auto shownDocks = docks();

    QList<QPointer<QWidget>> focuses;
    if (!shownDocks.isEmpty()) {
        focuses.append(focusWidget());
    }

    restoreDockedWindows(focuses);

    const bool layoutRestored =
            m_dockHost->restoreState(iniUser().mainWindowDocksState(), DOCKS_STATE_VERSION);

    // Without a saved layout the last added dock is current
    if (!layoutRestored) {
        raiseFirstDock();
    }

    for (PanelDock *dock : shownDocks) {
        dock->raise();
    }

    // The restoring hides the docks, moving the focus out of them
    setFocusToShown(focuses);
}

void MainWindow::raiseFirstDock()
{
    const auto docks = this->docks();
    if (!docks.isEmpty()) {
        docks.first()->raise();
    }
}

void MainWindow::restoreDockedWindows(QList<QPointer<QWidget>> &focuses)
{
    const QStringList groups = iniUser().mainWindowDocks();
    for (const QString &group : groups) {
        const WindowCode code = dockWindowCode(group);
        if (code != WindowNone && windowManager()->restoreDockedWindowByCode(code)) {
            // Set on its showing
            focuses.append(focusWidget());
        }
    }
}

void MainWindow::setFocusToShown(const QList<QPointer<QWidget>> &focuses)
{
    for (const auto &w : focuses) {
        if (w && isShownWidget(w)) {
            w->setFocus();
            return;
        }
    }
}

void MainWindow::updateLocked()
{
    const auto settings = Fort::settings();

    const bool passwordLocked = settings->isPasswordRequired();

    m_actLock->setVisible(!passwordLocked);
    m_actLock->setEnabled(settings->hasPassword());
    m_actUnlock->setVisible(passwordLocked);

    updateLockToolTip();

    // The docked windows are restored without the password: nothing can be done with them
    m_dockHost->setEnabled(!passwordLocked);

    m_menuBar->setLocked(passwordLocked);
    m_toolBar->setLocked(passwordLocked);
}

void MainWindow::updateLockToolTip()
{
    // Without it the tool tip is the action's text
    m_actLock->setToolTip(m_actLock->isEnabled() ? QString() : tr("No Password"));
}

void MainWindow::retranslateUi()
{
    this->unsetLocale();

    m_labelHint->setText(tr("Add a panel from the tool bar's \"Panels\" menu (+).\n"
                            "Or move a window here by its menu's \"Dock to My Fort\" item."));

    m_actLock->setText(tr("Lock"));
    m_actUnlock->setText(tr("Unlock"));

    updateLockToolTip();

    this->setWindowTitle(QApplication::applicationDisplayName());
}

void MainWindow::setupUi()
{
    setupLockActions();
    setupDockHost();

    auto layout = ControlUtil::createVLayout(/*margin=*/0);
    layout->setMenuBar(setupHeader());
    layout->addWidget(m_dockHost);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(600, 400);
}

void MainWindow::setupLockActions()
{
    m_actLock = new QAction(IconCache::icon(":/icons/lock.png"), QString(), this);
    m_actLock->setObjectName("actLock");
    connect(m_actLock, &QAction::triggered, windowManager(), &WindowManager::resetCheckedPassword);

    m_actUnlock = new QAction(IconCache::icon(":/icons/lock_open.png"), QString(), this);
    m_actUnlock->setObjectName("actUnlock");
    connect(
            m_actUnlock, &QAction::triggered, this,
            [] { windowManager()->checkPassword(WindowMain); }, Qt::QueuedConnection);
}

QWidget *MainWindow::setupHeader()
{
    auto logo = new LogoWidget(/*compact=*/true);
    logo->setContentsMargins(0, 0, 6, 0);

    // The logo beside the menu bar and the tool bar
    auto layout = new QGridLayout();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setColumnStretch(0, 1);

    m_menuBar = new MainMenuBar(this);
    m_menuBar->setObjectName("menuBar");

    m_toolBar = new MainToolBar(this, m_menuBar);
    m_toolBar->setObjectName("toolBar");

    layout->addWidget(m_menuBar, 0, 0);
    layout->addWidget(m_toolBar, 1, 0);
    layout->addWidget(logo, 0, 1, 2, 1);

    return ControlUtil::wrapToWidget(layout);
}

void MainWindow::setupDockHost()
{
    m_labelHint = ControlUtil::createWordWrapLabel();
    m_labelHint->setAlignment(Qt::AlignCenter);
    m_labelHint->setForegroundRole(QPalette::PlaceholderText);

    // QMainWindow's constructor adds Qt::Window to the flags
    m_dockHost = new QMainWindow(this);
    m_dockHost->setWindowFlags(Qt::Widget);
    m_dockHost->setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks
            | QMainWindow::AllowTabbedDocks);
    m_dockHost->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

    m_dockHost->setCentralWidget(m_labelHint);

    m_dockHost->installEventFilter(this);
}

void MainWindow::setupDockTabBar(QTabBar *tabBar)
{
    auto menuButtons = new TabBarMenuButtons(tabBar);

    connect(menuButtons, &TabBarMenuButtons::menuRequested, this,
            [this, tabBar](int index, const QPoint &globalPos) {
                if (auto dock = dockAtTab(tabBar, index)) {
                    dock->popupWindowMenu(globalPos);
                }
            });

    // Emitted before the switch: queued. Else the focus stays in the hidden tab's window
    connect(
            tabBar, &QTabBar::tabBarClicked, this,
            [this, tabBar = QPointer<QTabBar>(tabBar)](int index) {
                if (!tabBar || tabBar->currentIndex() != index)
                    return;

                if (auto dock = dockAtTab(tabBar, index)) {
                    setFocusToDock(dock);
                }
            },
            Qt::QueuedConnection);
}

void MainWindow::updateHint()
{
    m_labelHint->setVisible(docks().isEmpty());
}
