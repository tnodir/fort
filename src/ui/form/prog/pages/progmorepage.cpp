#include "progmorepage.h"

#include <QCheckBox>

#include <appinfo/appinfo.h>
#include <form/controls/controlutil.h>
#include <form/prog/programeditcontroller.h>
#include <util/fileutil.h>

ProgMorePage::ProgMorePage(ProgramEditController *ctrl, QWidget *parent) :
    ProgBasePage(ctrl, parent)
{
    setupController();
    setupUi();
}

void ProgMorePage::onPageInitialize(const App &app)
{
    m_cbKillChild->setChecked(app.killChild);
    m_cbParked->setChecked(app.parked);
    m_cbCheckFileChanges->setChecked(app.checkFileChanges);
    m_cbLogStat->setChecked(app.logStat);
    m_cbLogAllowedConn->setChecked(app.logAllowedConn);
    m_cbLogBlockedConn->setChecked(app.logBlockedConn);

    updateAcceptFileChanges();
}

void ProgMorePage::onRetranslateUi()
{
    m_cbKillChild->setText(tr("Kill child processes"));
    m_cbKillChild->setToolTip(tr("Stop the program from starting new child processes\n"
                                 "(restart the program after changing this option)"));

    m_cbParked->setText(tr("Parked"));
    m_cbParked->setToolTip(tr("Don't purge as obsolete"));

    m_cbCheckFileChanges->setText(tr("Check the file's changes"));
    m_cbCheckFileChanges->setToolTip(
            tr("Ask again, when a Program's file differs from the saved one\n\n"
               "No effect, when the option \"Ask again on a file's change\" is \"Never\",\n"
               "for a wildcard program with a publisher and for a Windows service.\n\n"
               "A wildcard program's file which can't be read is allowed,"
               " until it's read once and saved.")
            + "\n\n" + AppInfo::overwrittenFileText());

    m_cbAcceptFileChanges->setText(tr("Accept all the files' changes"));
    m_cbAcceptFileChanges->setToolTip(tr("Forget the saved files of the wildcard program:\n"
                                         "their next checked files are saved as they are"));

    m_cbLogStat->setText(tr("Collect Traffic Statistics"));

    m_cbLogAllowedConn->setText(tr("Collect allowed connections"));
    m_cbLogBlockedConn->setText(tr("Collect blocked connections"));
}

void ProgMorePage::setupController()
{
    connect(ctrl(), &ProgramEditController::fillAppFile, this, &ProgMorePage::fillAppFile);
    connect(ctrl(), &ProgramEditController::isWildcardSwitched, this,
            &ProgMorePage::updateAcceptFileChanges);
    connect(ctrl(), &ProgramEditController::exactPathChanged, this,
            &ProgMorePage::updateCheckFileChanges);
}

void ProgMorePage::setupUi()
{
    setupOptions();
    setupLogConn();

    // Main Layout
    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbKillChild);
    layout->addWidget(m_cbParked);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_cbCheckFileChanges);
    layout->addWidget(m_cbAcceptFileChanges);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_cbLogStat);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_cbLogAllowedConn);
    layout->addWidget(m_cbLogBlockedConn);
    layout->addStretch();

    this->setLayout(layout);
}

void ProgMorePage::setupOptions()
{
    // Kill Child
    m_cbKillChild = ControlUtil::createCheckBox(":/icons/scull.png");
    m_cbKillChild->setObjectName("cbKillChild");

    connect(m_cbKillChild, &QCheckBox::clicked, ctrl(),
            &ProgramEditController::warnDangerousOption);

    // Parked
    m_cbParked = ControlUtil::createCheckBox(":/icons/parking.png");
    m_cbParked->setObjectName("cbParked");

    // Check File Changes
    m_cbCheckFileChanges = ControlUtil::createCheckBox(":/icons/pencil.png");
    m_cbCheckFileChanges->setObjectName("cbCheckFileChanges");

    // Accept File Changes
    m_cbAcceptFileChanges = ControlUtil::createCheckBox();
    m_cbAcceptFileChanges->setObjectName("cbAcceptFileChanges");
}

void ProgMorePage::setupLogConn()
{
    // Collect Traffic Statistics
    m_cbLogStat = new QCheckBox();
    m_cbLogStat->setObjectName("cbLogStat");

    // Log Allowed Connections
    m_cbLogAllowedConn = new QCheckBox();
    m_cbLogAllowedConn->setObjectName("cbLogAllowedConn");

    // Log Blocked Connections
    m_cbLogBlockedConn = new QCheckBox();
    m_cbLogBlockedConn->setObjectName("cbLogBlockedConn");
}

void ProgMorePage::fillApp(App &app) const
{
    app.killChild = m_cbKillChild->isChecked();
    app.parked = m_cbParked->isChecked();
    app.checkFileChanges = m_cbCheckFileChanges->isChecked();
    app.logStat = m_cbLogStat->isChecked();
    app.logAllowedConn = m_cbLogAllowedConn->isChecked();
    app.logBlockedConn = m_cbLogBlockedConn->isChecked();
}

void ProgMorePage::fillAppFile(App &app, ProgramFileOptions &opt) const
{
    opt.acceptFileChanges = app.isWildcard && m_cbAcceptFileChanges->isChecked();
}

// A service's name has no file of its own
void ProgMorePage::updateCheckFileChanges(const QString &normPath)
{
    m_cbCheckFileChanges->setEnabled(FileUtil::isAppFile(normPath));
}

// A mask's files have their own snapshots
void ProgMorePage::updateAcceptFileChanges()
{
    m_cbAcceptFileChanges->setEnabled(isWildcard());
    m_cbAcceptFileChanges->setChecked(false);
}
