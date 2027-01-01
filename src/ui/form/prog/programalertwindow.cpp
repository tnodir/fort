#include "programalertwindow.h"

#include <QLayout>
#include <QToolButton>

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <form/conn/appalertconnswindow.h>
#include <form/conn/appalertpendingconnswindow.h>
#include <form/controls/controlutil.h>
#include <form/prog/pages/progmainpage.h>
#include <form/prog/pages/progpendingpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "programeditcontroller.h"
#include "putoffalerts.h"

using namespace Fort;

namespace {

// The alerted program's connection is logged after the program's alert
inline constexpr int pendingConnWaitMsec = 2000;

// The oldest pending connection's Program, except the given one: it's blocked by the timeout first
App pendingConnApp(const App &exceptApp, bool withPutOff)
{
    const auto connApp =
            windowManager()->putOffAlerts()->oldestConnApp(exceptApp.connApp(), withPutOff);
    if (connApp.isNull())
        return {};

    return confAppManager()->appByConnApp(connApp);
}

App alertingApp(bool withPutOff)
{
    const qint64 appId = windowManager()->putOffAlerts()->alertAppId(withPutOff);

    return confAppManager()->appById(appId);
}

// The pending connections' Program first
App alertApp(const App &savedApp, bool withPutOff)
{
    // The saved Program's pending connections are deleted by their reauthorization or asked later
    const App app = pendingConnApp(savedApp, withPutOff);
    if (app.hasConnApp())
        return app;

    return alertingApp(withPutOff);
}

}

ProgramAlertWindow::ProgramAlertWindow(QWidget *parent) : ProgramEditDialog(parent, {})
{
    // The alerted file is accepted by saving
    ctrl()->setAcceptFileChange(true);
    ctrl()->setAutoCheckVirusTotal(true);
    ctrl()->setWarnSuspiciousFile(true);

    setupUi();

    setupFormWindow();

    initialize();

    connect(confAppManager(), &ConfAppManager::appDeleted, this, &ProgramAlertWindow::onAppDeleted);
}

QString ProgramAlertWindow::iniGroup() const
{
    return IniUser::progAlertWindowGroup();
}

bool ProgramAlertWindow::isAutoActive() const
{
    return iniUser().progAlertWindowAutoActive();
}

void ProgramAlertWindow::showPutOffApps()
{
    m_withPutOff = true;

    // Opened with the put off programs only
    if (!ctrl()->app().hasConnApp()) {
        initialize();
    }
}

void ProgramAlertWindow::addConnFilter(const Conn &conn)
{
    showPendingPage(false);

    ProgramEditDialog::addConnFilter(conn);
}

void ProgramAlertWindow::saveWindowState(bool /*wasVisible*/)
{
    saveIniWindowGeometry();

    confManager()->saveIniUser();
}

void ProgramAlertWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(500, 400));
}

void ProgramAlertWindow::onWindowClosed()
{
    // Without an answer: the answered program is left before
    windowManager()->putOffAlerts()->putOffApp(ctrl()->app());
}

void ProgramAlertWindow::closeOnSave()
{
    windowManager()->putOffAlerts()->removeApp(ctrl()->app().connApp());

    if (continueSavedApp())
        return;

    switchApp(alertApp(ctrl()->app(), m_withPutOff));
}

AppConnsWindow *ProgramAlertWindow::createConnsWindow()
{
    return new AppAlertConnsWindow(ctrl()->app(), this);
}

AppPendingConnsWindow *ProgramAlertWindow::createPendingConnsWindow()
{
    return new AppAlertPendingConnsWindow(ctrl()->app(), this);
}

void ProgramAlertWindow::onAppDeleted(qint64 appId, const QString &appPath)
{
    const ConnApp deletedApp = { .confAppId = appId, .appPath = appPath };

    // By the path too: the window may be opened for the deleted program's paused connection
    if (deletedApp.isSameApp(ctrl()->app().connApp())) {
        switchApp({}); // The alerted app was deleted, close the alert window
    }
}

void ProgramAlertWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Alert Program"));

    m_btPendingView->setToolTip(tr("Paused Connection"));
}

void ProgramAlertWindow::onDefaultKeyPressed()
{
    // The paused connection's program is saved by its buttons only
    if (!mainPage()->isHidden()) {
        ProgramEditDialog::onDefaultKeyPressed();
    }
}

void ProgramAlertWindow::setupUi()
{
    setupPendingPage();
    setupPendingViewButton();

    // Modality
    this->setWindowModality(Qt::NonModal);

    // Top Window
    this->setWindowFlag(Qt::WindowStaysOnTopHint, iniUser().progAlertWindowAlwaysOnTop());
    this->setAttribute(Qt::WA_ShowWithoutActivating, !isAutoActive());
}

void ProgramAlertWindow::setupPendingPage()
{
    m_pendingPage = new ProgPendingPage(ctrl());
    m_pendingPage->setObjectName("pendingPage");
    m_pendingPage->setConnsActions(mainPage()->pendingConnsAction(), mainPage()->connsAction());
    m_pendingPage->hide();

    this->layout()->addWidget(m_pendingPage);

    connect(m_pendingPage, &ProgPendingPage::connsChanged, this,
            &ProgramAlertWindow::onPendingConnsChanged);
    connect(m_pendingPage, &ProgPendingPage::allConnsDecided, this,
            &ProgramAlertWindow::onPendingConnsDecided);
    connect(m_pendingPage, &ProgPendingPage::editRequested, this,
            [&] { switchPendingView(false); });
    connect(m_pendingPage, &ProgPendingPage::actionRequested, mainPage(),
            &ProgMainPage::saveAction);
    connect(m_pendingPage, &ProgPendingPage::timedAllowRequested, mainPage(),
            &ProgMainPage::saveTimedAllow);
    connect(m_pendingPage, &ProgPendingPage::ruleRequested, mainPage(), &ProgMainPage::saveRule);
    connect(m_pendingPage, &ProgPendingPage::addFilterRequested, this,
            &ProgramAlertWindow::addConnFilter);

    connect(mainPage(), &ProgMainPage::editRequested, this, [&] { showPendingPage(false); });
}

void ProgramAlertWindow::setupPendingViewButton()
{
    m_btPendingView = ControlUtil::createIconToolButton(
            ":/icons/question.png", [&] { switchPendingView(true); });
    m_btPendingView->setObjectName("btPendingView");
    m_btPendingView->hide();

    mainPage()->addCornerButton(m_btPendingView);
}

void ProgramAlertWindow::initialize()
{
    initializeApp(alertApp({}, m_withPutOff));
}

void ProgramAlertWindow::initializeApp(const App &app)
{
    ProgramEditDialog::initialize(app);

    showPendingPage(iniUser().progAlertWindowPendingView() && m_pendingPage->hasPendingConns());

    m_initTimer.start();

    onPendingConnsChanged();
}

void ProgramAlertWindow::switchApp(const App &app)
{
    initializeApp(app);

    if (!app.hasConnApp()) {
        close();
    }
}

bool ProgramAlertWindow::continueSavedApp()
{
    if (m_pendingPage->isHidden() || !m_pendingPage->hasRuleAskedConns())
        return false;

    const App &app = ctrl()->app();
    const App savedApp = confAppManager()->appByIdOrPath(app.appId, app.appPath);

    // All its paused connections are blocked
    if (savedApp.blocked)
        return false;

    initializeApp(savedApp);

    // After the initialization: a new program's cards are reloaded by its id
    m_pendingPage->setAppAskedConnsDecided();

    return m_pendingPage->hasPendingConns();
}

void ProgramAlertWindow::switchPendingView(bool on)
{
    iniUser().setProgAlertWindowPendingView(on);

    showPendingPage(on);
}

void ProgramAlertWindow::showPendingPage(bool on)
{
    // The shown page isn't switched under the user's cursor
    m_initTimer.invalidate();

    if (on) {
        m_pendingPage->moveToPending();

        mainPage()->hide();
        m_pendingPage->show();
        m_pendingPage->setFocus();
    } else {
        m_pendingPage->hide();
        mainPage()->show();
    }
}

void ProgramAlertWindow::onPendingConnsChanged()
{
    const bool hasPendingConns = m_pendingPage->hasPendingConns();

    m_btPendingView->setVisible(hasPendingConns);

    if (!hasPendingConns || !m_pendingPage->isHidden())
        return;

    if (!iniUser().progAlertWindowPendingView() || !m_initTimer.isValid())
        return;

    if (!m_initTimer.hasExpired(pendingConnWaitMsec)) {
        showPendingPage(true);
    }
}

void ProgramAlertWindow::onPendingConnsDecided()
{
    windowManager()->putOffAlerts()->putOffAlert(ctrl()->app());

    switchApp(pendingConnApp(ctrl()->app(), m_withPutOff));
}
