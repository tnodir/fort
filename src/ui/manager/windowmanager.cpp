#include "windowmanager.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QProcess>
#include <QScopedValueRollback>
#include <QStyle>
#include <QStyleHints>
#include <QToolTip>
#include <QWindow>

#include <conf/confmanager.h>
#include <form/conn/connectionswindow.h>
#include <form/controls/appstyle.h>
#include <form/controls/nativewindow.h>
#include <form/controls/tableview.h>
#include <form/controls/treeview.h>
#include <form/dialog/aboutdialog.h>
#include <form/dialog/commandpassworddialog.h>
#include <form/dialog/dialogutil.h>
#include <form/dialog/passworddialog.h>
#include <form/dialog/splashscreen.h>
#include <form/filtersim/filtersimwindow.h>
#include <form/graph/graphwindow.h>
#include <form/graph/taskbarhost.h>
#include <form/group/groupswindow.h>
#include <form/main/mainwindow.h>
#include <form/main/paneldock.h>
#include <form/opt/optionswindow.h>
#include <form/prog/programalertwindow.h>
#include <form/prog/programswindow.h>
#include <form/prog/putoffalerts.h>
#include <form/rule/ruleswindow.h>
#include <form/speedlimit/speedlimitswindow.h>
#include <form/svc/serviceswindow.h>
#include <form/timeperiod/timeperiodswindow.h>
#include <form/traf/trafficwindow.h>
#include <form/tray/trayicon.h>
#include <form/zone/zoneswindow.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <stat/statmanager.h>
#include <user/inigraph.h>
#include <user/usersettings.h>
#include <util/bitutil.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/osutil.h>

#include "nativeeventfilter.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("manager.window");

bool g_isFusionStyle = false;
bool g_isArgStyleSheet = false;
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
bool g_isDarkTheme = false;
#endif

QFont createDefaultFont()
{
    QFont font(
#if QT_VERSION < QT_VERSION_CHECK(6, 2, 0)
            IniUser::fontFamilyDefault(),
#else
            QStringList { IniUser::fontFamilyDefault() },
#endif
            IniUser::fontSizeDefault());

    // Rendered by DirectWrite even with the GDI font engine: GDI's full hinting shortens the
    // descenders of small fonts
    font.setHintingPreference(QFont::PreferVerticalHinting);

    return font;
}

QFont &defaultFontRef()
{
    static QFont g_font = createDefaultFont();

    return g_font;
}

int g_listIconSize = IniUser::listIconSizeDefault();

QAbstractItemView *listView(QWidget *w)
{
    if (auto tableView = qobject_cast<TableView *>(w))
        return tableView;

    return qobject_cast<TreeView *>(w);
}

QPalette appPalette()
{
    if (!g_isFusionStyle) {
        return QPalette();
    }

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    // Qt can't set the color scheme: the style's palette stays light
    if (g_isDarkTheme) {
        return GuiUtil::darkPalette();
    }
#endif

    return QApplication::style()->standardPalette();
}

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
// The tooltips have an own palette, of the system's theme by default
void refreshToolTipPalette()
{
    QToolTip::setPalette(appPalette());
}
#endif

bool isCapturableWindow(const QWidget *w)
{
    return qobject_cast<const FormWindow *>(w) || qobject_cast<const QDialog *>(w)
            || qobject_cast<const PanelDock *>(w);
}

// By the nearest top-level form: a docked window's dialogs follow the Main window
bool isExcludedFromCapture(const QWidget *window)
{
    const auto &ini = Fort::iniUser();

    for (auto w = window; w; w = w->parentWidget()) {
        const auto form = w->isWindow() ? qobject_cast<const FormWindow *>(w) : nullptr;
        const QString iniGroup = form ? form->captureIniGroup() : QString();

        if (!iniGroup.isEmpty()) {
            return ini.windowExcludeFromCapture(iniGroup);
        }
    }

    return ini.excludeFromCapture();
}

// The taskbar's graph is a top-level widget, but a native child of the taskbar's window
bool isEmbeddedWindow(const QWidget *w)
{
    const QWindow *window = w->windowHandle();

    return window && window->parent();
}

void updateWindowCapture(QWidget *w)
{
    if (!isCapturableWindow(w) || !w->isWindow())
        return;

    // Not by winId() before the native window's creation: it makes the window native for good, also
    // as a child, and its parent's children too. Qt misplaces the native windows docked into tabs.
    if (!w->internalWinId() || isEmbeddedWindow(w))
        return;

    const bool exclude = isExcludedFromCapture(w);

    if (!OsUtil::excludeWindowFromCapture(w, exclude) && exclude) {
        qCWarning(LC) << "Exclude from capture error:" << OsUtil::lastErrorCode()
                      << w->metaObject()->className();
    }
}

}

WindowManager::WindowManager(QObject *parent) :
    QObject(parent), m_taskbarHost(new TaskbarHost(this)), m_putOffAlerts(new PutOffAlerts(this))
{
}

bool WindowManager::hasForm(WindowCode code)
{
    constexpr quint32 windowForms = (1u << WindowCount) - 1;

    return (code & windowForms) != 0;
}

FormPointer &WindowManager::formByCode(WindowCode code) const
{
    Q_ASSERT(hasForm(code));

    int index = BitUtil::bitScanForward(code);

    if (Q_UNLIKELY(index < 0 || index >= WindowCount)) {
        Q_UNREACHABLE();
        index = 0;
    }

    return m_forms[index];
}

FormWindow *WindowManager::windowByCode(WindowCode code) const
{
    const auto &form = formByCode(code);
    return form.window();
}

MainWindow *WindowManager::mainWindow() const
{
    return static_cast<MainWindow *>(windowByCode(WindowMain));
}

ProgramsWindow *WindowManager::progWindow() const
{
    return static_cast<ProgramsWindow *>(windowByCode(WindowPrograms));
}

ProgramAlertWindow *WindowManager::progAlertWindow() const
{
    return static_cast<ProgramAlertWindow *>(windowByCode(WindowProgramAlert));
}

RulesWindow *WindowManager::rulesWindow() const
{
    return static_cast<RulesWindow *>(windowByCode(WindowRules));
}

OptionsWindow *WindowManager::optWindow() const
{
    return static_cast<OptionsWindow *>(windowByCode(WindowOptions));
}

TrafficWindow *WindowManager::trafWindow() const
{
    return static_cast<TrafficWindow *>(windowByCode(WindowTraffic));
}

ConnectionsWindow *WindowManager::connWindow() const
{
    return static_cast<ConnectionsWindow *>(windowByCode(WindowConnections));
}

ServicesWindow *WindowManager::servicesWindow() const
{
    return static_cast<ServicesWindow *>(windowByCode(WindowServices));
}

ZonesWindow *WindowManager::zonesWindow() const
{
    return static_cast<ZonesWindow *>(windowByCode(WindowZones));
}

GroupsWindow *WindowManager::groupsWindow() const
{
    return static_cast<GroupsWindow *>(windowByCode(WindowGroups));
}

SpeedLimitsWindow *WindowManager::speedLimitsWindow() const
{
    return static_cast<SpeedLimitsWindow *>(windowByCode(WindowSpeedLimits));
}

TimePeriodsWindow *WindowManager::timePeriodsWindow() const
{
    return static_cast<TimePeriodsWindow *>(windowByCode(WindowTimePeriods));
}

FilterSimWindow *WindowManager::filterSimWindow() const
{
    return static_cast<FilterSimWindow *>(windowByCode(WindowFilterSim));
}

FormPointer &WindowManager::graphFormById(int graphId) const
{
    Q_ASSERT(graphId >= 0 && graphId < IniGraph::maxCount);

    return (graphId == 0) ? formByCode(WindowGraph) : m_graphForms[graphId - 1];
}

GraphWindow *WindowManager::graphWindow(int graphId) const
{
    const auto &form = graphFormById(graphId);
    return qobject_cast<GraphWindow *>(form.window()); // not the taskbar's one
}

void WindowManager::setUp()
{
    setupAppPalette();

    // The "-stylesheet" argument has priority over the option
    g_isArgStyleSheet = !qApp->styleSheet().isEmpty();

    setupNativeWindow();
    setupConfManager();

    m_putOffAlerts->setUp();

    qApp->installEventFilter(this);

    connect(m_taskbarHost, &TaskbarHost::windowOverlaid, this, &updateWindowCapture);

    connect(qApp, &QCoreApplication::aboutToQuit, this, &WindowManager::quitApp);

    connect(settings(), &FortSettings::passwordCheckedChanged, this,
            &WindowManager::onPasswordCheckedChanged);
}

void WindowManager::tearDown()
{
    closeAll();
}

void WindowManager::initialize()
{
    if (!m_trayIcon) {
        m_trayIcon = new TrayIcon(this);
    }

    setupByIniUser();

    const auto &ini = Fort::iniUser();

    if (ini.splashWindowVisible() && !settings()->noSplash()) {
        showSplashScreen();
    }

    showGraphWindows();

    if (!Fort::ini().setupWizardShown()) {
        showSetupWizardWindow();
    }
}

bool WindowManager::restoreDockedWindowByCode(WindowCode code)
{
    auto &form = formByCode(code);
    return form.restoreDocked();
}

bool WindowManager::dockWindowByCode(WindowCode code)
{
    auto &form = formByCode(code);
    return form.moveToDock();
}

bool WindowManager::undockWindowByCode(WindowCode code, const std::optional<QPoint> &pos)
{
    auto &form = formByCode(code);
    return form.moveToWindow(pos);
}

void WindowManager::closeDockedWindows()
{
    walkForms([](FormPointer &form) {
        if (form.dock()) {
            form.close();
        }
    });
}

QFont WindowManager::defaultFont()
{
    return defaultFontRef();
}

QSize WindowManager::listIconSize()
{
    return QSize(g_listIconSize, g_listIconSize);
}

void WindowManager::setupAppPalette()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            &WindowManager::refreshAppPalette);
#endif
}

void WindowManager::refreshAppPalette()
{
    QApplication::setPalette(appPalette());

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    refreshToolTipPalette();
#endif
}

void WindowManager::setupNativeWindow()
{
    m_nativeWindow = new NativeWindow();

    // Font
    m_nativeWindow->setFont(defaultFont());

    // Register Native events
    auto nativeEventFilter = Fort::dependency<NativeEventFilter>();

    nativeEventFilter->registerSessionNotification(nativeWindow()->winId());

    connect(nativeEventFilter, &NativeEventFilter::sessionLocked, this,
            [&] { settings()->resetCheckedPassword(FortSettings::UnlockSession); });
}

void WindowManager::closeNativeWindow()
{
    if (!nativeWindow())
        return;

    // Unregister Native events
    auto nativeEventFilter = Fort::nativeEventFilter();

    nativeEventFilter->unregisterHotKeys();
    nativeEventFilter->unregisterSessionNotification(nativeWindow()->winId());

    // Delete later
    m_nativeWindow->deleteLater();
    m_nativeWindow = nullptr;
}

void WindowManager::setupConfManager()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::iniUserChanged, this, &WindowManager::setupByIniUser);
}

void WindowManager::setupByIniUser()
{
    const auto &ini = Fort::iniUser();

    updateTheme(ini);
    updateStyle(ini);
    updateStyleSheet(ini);
    updateFont(ini);
    updateListIconSize(ini);
    updateWindowsCapture();
    updateTrayIconVisibility(ini);
    updateGraphWindowsVisibility();
}

void WindowManager::updateTheme(const IniUser &ini)
{
    const int colorScheme = IniUser::colorSchemeByName(ini.theme());

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QApplication::styleHints()->setColorScheme(Qt::ColorScheme(colorScheme));
#else
    g_isDarkTheme = (colorScheme == IniUser::ColorSchemeDark);

    refreshAppPalette();
#endif
}

void WindowManager::updateStyle(const IniUser &ini)
{
    const QString style = ini.style();

    g_isFusionStyle = (style == ini.styleDefault());

    QApplication::setStyle(new AppStyle(style));

    refreshAppPalette();
}

void WindowManager::updateStyleSheet(const IniUser &ini)
{
    if (g_isArgStyleSheet)
        return;

    // A relative path is from the program's folder
    const QString path = ini.styleSheetPath();
    const QString filePath =
            path.isEmpty() ? QString() : QDir(FileUtil::appBinLocation()).absoluteFilePath(path);

    // Cleared by a missing file
    const QString styleSheet =
            FileUtil::fileExists(filePath) ? QLatin1String("file:///") + filePath : QString();

    if (qApp->styleSheet() == styleSheet)
        return;

    qApp->setStyleSheet(styleSheet);
}

void WindowManager::updateFont(const IniUser &ini)
{
    QFont &font = defaultFontRef();

    QFont newFont = font;
    newFont.setFamily(ini.fontFamily());
    newFont.setPointSize(ini.fontSize());

    if (GuiUtil::isSameFont(newFont, font))
        return;

    const QFont oldFont = font;
    font = newFont;

    // The windows of the default font
    const auto widgets = QApplication::topLevelWidgets();
    for (QWidget *w : widgets) {
        if (GuiUtil::isSameFont(w->font(), oldFont)) {
            w->setFont(font);
        }
    }
}

void WindowManager::updateListIconSize(const IniUser &ini)
{
    const int iconSize = ini.listIconSize();
    if (g_listIconSize == iconSize)
        return;

    g_listIconSize = iconSize;

    const QSize size = listIconSize();

    const auto widgets = QApplication::allWidgets();
    for (QWidget *w : widgets) {
        if (auto view = listView(w)) {
            view->setIconSize(size);
        }
    }
}

void WindowManager::updateWindowsCapture()
{
    const auto widgets = QApplication::topLevelWidgets();
    for (QWidget *w : widgets) {
        updateWindowCapture(w);
    }
}

void WindowManager::updateTrayIconVisibility(const IniUser &ini)
{
    if (ini.trayShowIcon()) {
        showTrayIcon();
    } else {
        closeTrayIcon();

        if (ini.mainWindowAutoShowWindow() && !mainWindow()) {
            showMainWindow();
        }
    }
}

bool WindowManager::showGraphWindow(int graphId)
{
    auto &form = graphFormById(graphId);
    return form.show(/*activate=*/false);
}

bool WindowManager::closeGraphWindow(int graphId)
{
    auto &form = graphFormById(graphId);
    return form.close();
}

void WindowManager::switchGraphWindow(int graphId)
{
    if (isGraphWindowShown(graphId)) {
        closeGraphWindow(graphId);
    } else {
        showGraphWindow(graphId);
    }
}

void WindowManager::deleteGraphWindow(int graphId)
{
    auto &form = graphFormById(graphId);
    form.close(/*isAppQuitting=*/true); // deletes the window hidden on close too
}

void WindowManager::recreateGraphWindow(int graphId)
{
    // Closed, then shown anew, if it was
    const bool wasShown = isGraphWindowShown(graphId);

    deleteGraphWindow(graphId);

    if (wasShown) {
        showGraphWindow(graphId);
    }
}

bool WindowManager::isGraphWindowShown(int graphId) const
{
    const auto &form = graphFormById(graphId);
    return form.isShown();
}

void WindowManager::showGraphWindows()
{
    auto &ini = Fort::iniUser();

    const auto graphIds = ini.graphWindowIds();

    for (const int graphId : graphIds) {
        if (IniGraph(ini, graphId).visible()) {
            showGraphWindow(graphId);
        }
    }
}

void WindowManager::updateGraphWindowsVisibility()
{
    const auto graphIds = Fort::iniUser().graphWindowIds();

    for (const int graphId : graphIds) {
        updateGraphWindowVisibility(graphId);
    }
}

void WindowManager::updateGraphWindowHost(int graphId)
{
    const auto &form = graphFormById(graphId);

    if (form.isHostChanged()) {
        recreateGraphWindow(graphId);
    }
}

void WindowManager::updateGraphWindowVisibility(int graphId)
{
    const IniGraph iniGraph(Fort::iniUser(), graphId);

    updateGraphWindowHost(graphId);

    auto &form = graphFormById(graphId);
    if (form.isShown())
        return;

    if (iniGraph.hideOnClose()) {
        if (!form.window()) {
            form.initialize();
        }
    } else {
        form.close();
    }
}

void WindowManager::showTrayIcon()
{
    m_trayIcon->show();
}

void WindowManager::closeTrayIcon()
{
    m_trayIcon->hide();
}

void WindowManager::showTrayMessage(const QString &message, tray::MessageType type)
{
    if (m_trayIcon) {
        m_trayIcon->showTrayMessage(message, type);
    }
}

void WindowManager::showSplashScreen()
{
    auto splash = new SplashScreen(); // auto-deleted on close
    splash->showFading();
}

bool WindowManager::exposeMainWindow()
{
    return showMainWindow(/*expose=*/true);
}

void WindowManager::showAboutBox()
{
    AboutDialog::show();
}

bool WindowManager::showProgramEditForm(const QString &appPath)
{
    openProgramEditForm(appPath);
    return true;
}

ProgramEditDialog *WindowManager::openProgramEditForm(
        const QString &appPath, qint64 appId, FormWindow *parentForm)
{
    return ProgramsWindow::openProgramByPath(appPath, appId, parentForm);
}

bool WindowManager::showProgramAlertWindow(bool byUser)
{
    // No alerts to review: don't flash the empty window
    if (!progAlertWindow() && !m_putOffAlerts->hasAlertApp(/*withPutOff=*/byUser)) {
        return byUser && showProgramsWindow();
    }

    if (!showWindowByCode(WindowProgramAlert, /*activate=*/false))
        return false;

    auto w = progAlertWindow();

    if (byUser) {
        w->showPutOffApps();
    }

    if (byUser || w->isAutoActive()) {
        w->activateWindow();
    }

    return true;
}

bool WindowManager::showServicesWindowService(const QString &serviceName)
{
    if (!showServicesWindow())
        return false;

    servicesWindow()->selectService(serviceName);

    return true;
}

bool WindowManager::showOptionsWindowTab(int index)
{
    if (!showOptionsWindow())
        return false;

    optWindow()->selectTab(index);

    return true;
}

bool WindowManager::showZonesWindowZone(int zoneId)
{
    if (!showZonesWindow())
        return false;

    zonesWindow()->selectZone(zoneId);

    return true;
}

bool WindowManager::showFilterSimWindowConn(const Conn &conn)
{
    if (!showFilterSimWindow())
        return false;

    FilterSimConn simConn;
    simConn.setConn(conn);

    filterSimWindow()->initialize(simConn);

    return true;
}

bool WindowManager::setWindowVisibleByCode(
        WindowCode code, const QVariant &visibleOrSwitch, bool activate)
{
    const bool visible =
            !visibleOrSwitch.isNull() ? visibleOrSwitch.toBool() : !isAnyWindowOpen(code);

    if (visible) {
        return showWindowByCode(code, activate);
    }

    closeWindowByCode(code);
    return true;
}

bool WindowManager::showWindowByCode(WindowCode code, bool activate, bool expose)
{
    auto &form = formByCode(code);
    return form.show(activate, expose);
}

bool WindowManager::closeWindowByCode(WindowCode code)
{
    auto &form = formByCode(code);
    return form.close();
}

void WindowManager::switchWindowByCode(WindowCode code)
{
    if (isAnyWindowOpen(code)) {
        closeWindowByCode(code);
    } else {
        showWindowByCode(code);
    }
}

void WindowManager::saveAllWindowStates()
{
    walkForms([](FormPointer &form) {
        if (form.isShown()) {
            form.window()->saveWindowState(/*wasVisible=*/true);
        }
    });
}

void WindowManager::closeAllWindows(bool isAppQuitting)
{
    emit aboutToCloseAllWindows();

    walkForms([=](FormPointer &form) { form.close(isAppQuitting); });

    // The closed Alert Program window puts its program off
    m_putOffAlerts->clear();
}

void WindowManager::walkForms(const std::function<void(FormPointer &form)> &func) const
{
    for (auto &form : m_forms) {
        func(form);
    }

    for (auto &form : m_graphForms) {
        func(form);
    }
}

void WindowManager::closeAll()
{
    closeAllWindows();

    closeTrayIcon();
    closeNativeWindow();
}

void WindowManager::quitApp()
{
    if (m_isAppQuitting)
        return;

    m_isAppQuitting = true;

    closeAll();
}

bool WindowManager::eventFilter(QObject *watched, QEvent *event)
{
    // The Quit event closes the windows as by the user: close them before as on quit
    if (event->type() == QEvent::Quit) {
        quitApp();
    }

    // A new native window, e.g. of an undocked one
    if (event->type() == QEvent::WinIdChange) {
        updateWindowCapture(qobject_cast<QWidget *>(watched));
    }

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    // Qt has just reset the tooltips' palette to the system theme's one.
    // The window's widget gets the event too: react to the window's one only
    if (event->type() == QEvent::ThemeChange && watched->isWindowType()) {
        refreshToolTipPalette();
    }
#endif

    return QObject::eventFilter(watched, event);
}

void WindowManager::quit()
{
    quitApp();

    OsUtil::quit("user request");
}

void WindowManager::processRestartRequired(const QString &info)
{
    const QString title = tr("Restart Required");
    const QString text = tr("Restart Now?") + "\n\n" + info;

    showConfirmBox(this, [&] { OsUtil::restart(); }, text, title);
}

bool WindowManager::isPasswordUnlocked() const
{
    return isAnyWindowUnlocked() || !settings()->isPasswordRequired();
}

bool WindowManager::checkWindowPassword(WindowCode code)
{
    if ((code & WindowPasswordProtected) == 0)
        return true;

    return checkPassword();
}

bool WindowManager::checkPassword(WindowCode code)
{
    const auto settings = Fort::settings();

    // The confirmed command runs with a password dialog open too
    if (settings->passwordTemporaryChecked())
        return true;

    if (isPasswordDialogOpen()) {
        activateModalWidget();
        return false;
    }

    if (isPasswordUnlocked())
        return true;

    return checkPasswordDialog(code, settings);
}

bool WindowManager::confirmCommand(const QString &commandText)
{
    if (isCommandDialogOpen()) {
        activateModalWidget();
        return false;
    }

    CommandPasswordDialog box(commandText);

    const QScopedValueRollback<PasswordDialog *> dialogGuard(m_commandDialog, &box);

    return execPasswordDialog(box);
}

void WindowManager::closePasswordDialog()
{
    if (m_passwordDialog) {
        m_passwordDialog->reject();
    }
}

void WindowManager::closeCommandDialog()
{
    if (m_commandDialog) {
        m_commandDialog->reject();
    }
}

void WindowManager::resetCheckedPassword()
{
    m_unlockedWindows = 0;

    settings()->resetCheckedPassword();
}

void WindowManager::showErrorBox(const QString &text, const QString &title, QWidget *parent)
{
    showMessageBox(QMessageBox::Warning, text, title, parent);
}

void WindowManager::showInfoBox(const QString &text, const QString &title, QWidget *parent)
{
    showMessageBox(QMessageBox::Information, text, title, parent);
}

void WindowManager::showConfirmBox(QObject *context, const std::function<void()> &onConfirmed,
        const QString &text, const QString &title)
{
    showQuestionBox(
            context,
            [=](bool confirmed) {
                if (confirmed) {
                    onConfirmed();
                }
            },
            text, title);
}

void WindowManager::showQuestionBox(QObject *context,
        const std::function<void(bool confirmed)> &onFinished, const QString &text,
        const QString &title)
{
    showChoiceBox(context,
            [=](int button) {
                const bool confirmed = (button == QMessageBox::Yes);
                onFinished(confirmed);
            },
            { .icon = QMessageBox::Question,
                    .buttons = QMessageBox::Yes | QMessageBox::No,
                    .text = text,
                    .title = title });
}

void WindowManager::showChoiceBox(QObject *context,
        const std::function<void(int button)> &onFinished, const MessageBoxArg &ba)
{
    auto box = DialogUtil::createMessageBox(ba);

    connect(context, &QObject::destroyed, box, &QWidget::close);
    connect(box, &QMessageBox::finished, context, onFinished, Qt::QueuedConnection);

    DialogUtil::showDialog(box);
}

void WindowManager::showMessageBox(
        QMessageBox::Icon icon, const QString &text, const QString &title, QWidget *parent)
{
    auto box = DialogUtil::createMessageBox(
            {
                    .icon = icon,
                    .buttons = QMessageBox::Ok,
                    .text = text,
                    .title = title,
            },
            parent);

    DialogUtil::showDialog(box);
}

bool WindowManager::checkPasswordDialog(WindowCode code, FortSettings *settings)
{
    PasswordDialog box;

    const QScopedValueRollback<PasswordDialog *> dialogGuard(m_passwordDialog, &box);

    if (!execPasswordDialog(box))
        return false;

    windowUnlocked(code);

    settings->setPasswordChecked(true, FortSettings::UnlockType(box.unlockType()));

    return true;
}

bool WindowManager::execPasswordDialog(PasswordDialog &box)
{
    const bool isNested = isPasswordDialogOpen();

    if (!isNested) {
        windowOpened(WindowPasswordDialog);
    }

    DialogUtil::setupModalDialog(&box);
    DialogUtil::showDialog(&box);

    const bool accepted = (box.exec() == QDialog::Accepted);

    if (!isNested) {
        windowClosed(WindowPasswordDialog);
    }

    const QString password = box.password();

    return accepted && !password.isEmpty() && confManager()->checkPassword(password);
}

void WindowManager::onPasswordCheckedChanged()
{
    // The windows opened while the password was required are unlocked now
    if (!settings()->isPasswordRequired()) {
        m_unlockedWindows |= (m_openedWindows & WindowPasswordUnlocking);
    }
}

void WindowManager::windowOpened(WindowCode code, int id)
{
    if (code == WindowGraph) {
        emit graphWindowVisibilityChanged(id, /*isVisible=*/true);
    }

    // The windows of a code are tracked by the first one's state
    if (id != 0)
        return;

    m_openedWindows |= code;

    if (!settings()->isPasswordRequired()) {
        m_unlockedWindows |= (code & WindowPasswordUnlocking);
    }

    emit windowVisibilityChanged(code, /*isVisible=*/true);
}

bool WindowManager::isAnyWindowOpen(quint32 codes) const
{
    return (m_openedWindows & codes) != 0;
}

void WindowManager::windowUnlocked(WindowCode code)
{
    if (code == WindowNone)
        return;

    m_unlockedWindows |= code;
}

bool WindowManager::isAnyWindowUnlocked() const
{
    return m_unlockedWindows != 0;
}

void WindowManager::windowClosed(WindowCode code, int id)
{
    if (code == WindowGraph) {
        emit graphWindowVisibilityChanged(id, /*isVisible=*/false);
    }

    if (id != 0)
        return;

    m_openedWindows &= ~code;
    m_unlockedWindows &= ~code;

    emit windowVisibilityChanged(code, /*isVisible=*/false);

    if (!isAnyWindowUnlocked()) {
        settings()->resetCheckedPassword(FortSettings::UnlockWindow);
    }
}

bool WindowManager::activateModalWidget()
{
    auto w = QApplication::activeModalWidget();
    if (w && w->windowModality() == Qt::ApplicationModal) {
        WidgetWindow::showWidget(w);
        return true;
    }
    return false;
}
