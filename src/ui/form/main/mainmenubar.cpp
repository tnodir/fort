#include "mainmenubar.h"

#include <driver/drivermanager.h>
#include <form/controls/applinks.h>
#include <form/tray/trayicon.h>
#include <fortglobal.h>
#include <manager/translationmanager.h>
#include <manager/windowmanager.h>
#include <report/reportmanager.h>
#include <util/iconcache.h>

#include "backupcontroller.h"
#include "mainwindow.h"
#include "reportcontroller.h"

using namespace Fort;

MainMenuBar::MainMenuBar(MainWindow *mainWindow) : QMenuBar(mainWindow), m_mainWindow(mainWindow)
{
    setupUi();

    connect(translationManager(), &TranslationManager::languageChanged, this,
            &MainMenuBar::retranslateUi);
    retranslateUi();
}

void MainMenuBar::retranslateUi()
{
    m_fileMenu->setTitle(tr("File"));

    m_backupMenu->setTitle(tr("Backup"));
    m_actExport->setText(tr("Export"));
    m_actExportSettings->setText(tr("Export settings only"));
    m_actImport->setText(tr("Import"));
    m_actImportApps->setText(tr("Import new programs"));

    m_toolsMenu->setTitle(tr("Tools"));
    m_actReviewAlerts->setText(tr("Review Alerts"));

    m_windowMenu->setTitle(tr("Window"));
    m_actInstallation->setText(tr("Installation"));
    m_actSetupWizard->setText(tr("Setup Wizard"));
    m_actResetLayout->setText(tr("Reset Layout"));

    m_helpMenu->setTitle(tr("Help"));
    m_actHelp->setText(AppLinks::text(AppLinks::LinkHelp));
    for (int i = 0; i < m_linkActions.size(); ++i) {
        m_linkActions[i]->setText(AppLinks::text(AppLinks::Link(i)));
    }
    m_actCreateReport->setText(tr("Create Report Archive"));
    m_actCheckUpdates->setText(tr("Check for Updates"));
    m_actAbout->setText(tr("About"));
}

void MainMenuBar::setLocked(bool locked)
{
    m_locked = locked;

    m_backupMenu->setEnabled(!locked);
    updateCreateReportEnabled();
}

void MainMenuBar::updateInstallationIcon()
{
    QIcon icon = IconCache::icon(":/icons/server_components.png");

    // The action stays enabled: the gray icon is the icon's disabled mode shown as the normal one
    if (!driverManager()->isDeviceOpened()) {
        // The tool bar's icon size isn't known yet: take the icon's own one, it's scaled when drawn
        const QSize size = icon.actualSize(QSize(256, 256));

        icon = QIcon(icon.pixmap(size, QIcon::Disabled));
    }

    m_actInstallation->setIcon(icon);
}

void MainMenuBar::updateCreateReportEnabled()
{
    m_actCreateReport->setEnabled(!m_locked && !reportManager()->isSaving());
}

void MainMenuBar::setupUi()
{
    setupFileMenu();
    setupToolsMenu();
    setupWindowMenu();
    setupHelpMenu();
}

void MainMenuBar::setupFileMenu()
{
    const auto trayMenu = windowManager()->trayIcon()->menu();

    m_fileMenu = addMenu(QString());

    m_fileMenu->addAction(m_mainWindow->lockAction());
    m_fileMenu->addAction(m_mainWindow->unlockAction());

    m_fileMenu->addSeparator();

    setupBackupMenu();

    m_fileMenu->addSeparator();

    m_fileMenu->addAction(trayMenu->quitAction());
}

void MainMenuBar::setupBackupMenu()
{
    m_backupMenu = m_fileMenu->addMenu(IconCache::icon(":/icons/save_as.png"), QString());

    m_actExport = m_backupMenu->addAction(IconCache::icon(":/icons/disk.png"), QString());
    m_actExport->setObjectName("actExport");
    m_actExportSettings = m_backupMenu->addAction(IconCache::icon(":/icons/cog.png"), QString());
    m_actExportSettings->setObjectName("actExportSettings");
    m_actImport = m_backupMenu->addAction(IconCache::icon(":/icons/folder.png"), QString());
    m_actImport->setObjectName("actImport");
    m_actImportApps =
            m_backupMenu->addAction(IconCache::icon(":/icons/application.png"), QString());
    m_actImportApps->setObjectName("actImportApps");

    auto ctrl = new BackupController(this);

    connect(m_actExport, &QAction::triggered, ctrl, [ctrl] { ctrl->exportBackup(); });
    connect(m_actExportSettings, &QAction::triggered, ctrl,
            [ctrl] { ctrl->exportBackup(/*withStat=*/false); });
    connect(m_actImport, &QAction::triggered, ctrl, &BackupController::confirmImportBackup);
    connect(m_actImportApps, &QAction::triggered, ctrl, &BackupController::confirmImportAppsBackup);
}

void MainMenuBar::setupToolsMenu()
{
    m_toolsMenu = addMenu(QString());

    m_actReviewAlerts = m_toolsMenu->addAction(IconCache::icon(":/icons/error.png"), QString());
    m_actReviewAlerts->setObjectName("actReviewAlerts");
    connect(m_actReviewAlerts, &QAction::triggered, windowManager(),
            [] { windowManager()->showProgramAlertWindow(); });
}

void MainMenuBar::setupWindowMenu()
{
    m_windowMenu = addMenu(QString());

    m_actInstallation = m_windowMenu->addAction(QString());
    m_actInstallation->setObjectName("actInstallation");
    connect(m_actInstallation, &QAction::triggered, windowManager(),
            &WindowManager::showInstallationWindow);
    connect(driverManager(), &DriverManager::isDeviceOpenedChanged, this,
            &MainMenuBar::updateInstallationIcon);
    updateInstallationIcon();

    m_actSetupWizard = m_windowMenu->addAction(IconCache::icon(":/icons/wand.png"), QString());
    m_actSetupWizard->setObjectName("actSetupWizard");
    connect(m_actSetupWizard, &QAction::triggered, windowManager(),
            &WindowManager::showSetupWizardWindow);

    m_windowMenu->addSeparator();

    m_actResetLayout =
            m_windowMenu->addAction(IconCache::icon(":/icons/arrow_refresh_small.png"), QString());
    m_actResetLayout->setObjectName("actResetLayout");
    connect(m_actResetLayout, &QAction::triggered, m_mainWindow, &MainWindow::resetDocksLayout);
}

void MainMenuBar::setupHelpMenu()
{
    m_helpMenu = addMenu(QString());
    m_helpMenu->setToolTipsVisible(true);

    m_actHelp = m_mainWindow->helpAction();
    m_actHelp->setObjectName("actHelp");
    m_actHelp->setIcon(IconCache::icon(AppLinks::iconPath(AppLinks::LinkHelp)));
    m_helpMenu->addAction(m_actHelp);

    m_helpMenu->addSeparator();

    // The Help link is opened by the Help action
    for (int i = 0; i < AppLinks::LinkHelp; ++i) {
        const auto link = AppLinks::Link(i);

        auto a = m_helpMenu->addAction(IconCache::icon(AppLinks::iconPath(link)), {});
        a->setToolTip(AppLinks::path(link));
        a->setVisible(AppLinks::isVisible(link));

        connect(a, &QAction::triggered, this, [=] { AppLinks::open(link); });

        m_linkActions.append(a);
    }

    m_helpMenu->addSeparator();

    m_actCreateReport = m_helpMenu->addAction(IconCache::icon(":/icons/report.png"), QString());
    m_actCreateReport->setObjectName("actCreateReport");

    auto reportCtrl = new ReportController(this);

    connect(m_actCreateReport, &QAction::triggered, reportCtrl, &ReportController::createReport);
    connect(reportManager(), &ReportManager::savingChanged, this,
            &MainMenuBar::updateCreateReportEnabled);

    m_actCheckUpdates = m_helpMenu->addAction(IconCache::icon(":/icons/download.png"), QString());
    m_actCheckUpdates->setObjectName("actCheckUpdates");
    connect(m_actCheckUpdates, &QAction::triggered, windowManager(),
            &WindowManager::showUpdatesWindow);

    m_actAbout = m_helpMenu->addAction(IconCache::icon(":/icons/information.png"), QString());
    m_actAbout->setObjectName("actAbout");
    connect(m_actAbout, &QAction::triggered, windowManager(), &WindowManager::showAboutBox);
}
