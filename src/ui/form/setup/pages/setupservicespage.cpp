#include "setupservicespage.h"

#include <QCheckBox>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QVBoxLayout>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <form/controls/controlutil.h>
#include <form/opt/optionscontroller.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/serviceinfomanager.h>
#include <manager/windowmanager.h>
#include <util/fileutil.h>
#include <util/service/serviceinfo.h>

using namespace Fort;

namespace {

// The Network Connectivity Status Indicator is of "Network Location Awareness" till Windows 10,
// of "Network List Service" since Windows 11 and Server 2022
const char *connectivityServiceName()
{
    const bool isListService = QOperatingSystemVersion::current()
            >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 20348);

    return isListService ? "netprofm" : "NlaSvc";
}

// Sync with hintTexts()
const QStringList setupServiceNames = { "Dnscache", "Dhcp", connectivityServiceName(), "W32Time",
    "CryptSvc" };

QVector<ServiceInfo> loadSetupServices()
{
    QVector<ServiceInfo> list;

    for (const ServiceInfo &info : ServiceInfoManager::loadServiceInfoList()) {
        if (setupServiceNames.contains(info.serviceName, Qt::CaseInsensitive)) {
            list.append(info);
        }
    }

    return list;
}

ServiceInfo serviceInfoByName(
        const QVector<ServiceInfo> &serviceInfoList, const QString &serviceName)
{
    for (const ServiceInfo &info : serviceInfoList) {
        if (info.serviceName.compare(serviceName, Qt::CaseInsensitive) == 0)
            return info;
    }

    return {};
}

// The alerted or publisher's program's action isn't the user's choice
bool isServiceDecided(const App &app)
{
    return app.isValid() && !app.alerted && !app.trustPublisher;
}

bool isServiceAllowed(const App &app)
{
    return isServiceDecided(app) && app.action() == App::ActionAllow;
}

App serviceApp(const QString &serviceName)
{
    return confAppManager()->appByPath(FileUtil::svcHostServicePath(serviceName));
}

}

SetupServicesPage::SetupServicesPage(OptionsController *ctrl, QWidget *parent) :
    SetupBasePage(ctrl, parent)
{
    setupUi();
    setupController();
}

QString SetupServicesPage::title() const
{
    return tr("Basic Services");
}

QString SetupServicesPage::summaryText() const
{
    return tr("Windows and most of the programs need these services to work with the network.");
}

QString SetupServicesPage::descriptionText() const
{
    return tr("The checked ones are added to the Programs list as allowed, so they aren't blocked "
              "or asked about in any Filter Mode.");
}

void SetupServicesPage::onRetranslateUi()
{
    SetupBasePage::onRetranslateUi();

    for (QCheckBox *checkBox : std::as_const(m_cbServices)) {
        if (!checkBox->isEnabled()) {
            checkBox->setToolTip(tr("Already allowed in the Programs list"));
        }
    }

    m_labelTrack->setText(settings()->hasMasterAdmin()
                    ? tr("Some of these services share a process with other ones. The checked ones "
                         "will get their own processes, after the computer is restarted.")
                    : tr("Some of these services share a process with other ones and can't be told "
                         "from them. Run Fort Firewall as Administrator or install its Windows "
                         "Service to give them their own processes."));
}

void SetupServicesPage::setupController()
{
    connect(ctrl(), &OptionsController::saved, this, &SetupServicesPage::onSaved);
}

void SetupServicesPage::setupUi()
{
    const auto serviceInfoList = loadSetupServices();
    const auto servicesToTrack = ServiceInfoManager::servicesToTrack(serviceInfoList);

    auto layout = new QVBoxLayout();

    for (const QString &serviceName : setupServiceNames) {
        const QString displayName = serviceInfoByName(serviceInfoList, serviceName).displayName;
        const bool toTrack = !serviceInfoByName(servicesToTrack, serviceName).serviceName.isEmpty();

        auto checkBox = createServiceCheckBox(serviceName, displayName, toTrack);
        m_cbServices.append(checkBox);

        addWidgetWithHint(layout, checkBox);
    }

    // Shared Processes' Warning
    m_labelTrack = ControlUtil::createLabel();

    auto trackWarning = ControlUtil::createWarning(m_labelTrack);
    if (servicesToTrack.isEmpty()) {
        trackWarning->hide();
    }

    layout->addWidget(trackWarning);

    setupPageLayout(layout);
}

QCheckBox *SetupServicesPage::createServiceCheckBox(
        const QString &serviceName, const QString &displayName, bool toTrack)
{
    const App app = serviceApp(serviceName);
    const bool isAllowed = isServiceAllowed(app);

    auto c = ControlUtil::createCheckBox();
    c->setObjectName("cb" + serviceName);
    c->setText(
            displayName.isEmpty() ? serviceName : QString("%1 (%2)").arg(displayName, serviceName));
    c->setChecked(isAllowed || !isServiceDecided(app));
    c->setEnabled(!isAllowed || toTrack);

    return c;
}

void SetupServicesPage::onSaved()
{
    const QStringList serviceNames = checkedServiceNames();

    allowServices(serviceNames);

    if (settings()->hasMasterAdmin()) {
        trackServices(serviceNames);
    }
}

QStringList SetupServicesPage::checkedServiceNames() const
{
    QStringList list;

    for (int i = 0; i < m_cbServices.size(); ++i) {
        if (m_cbServices.at(i)->isChecked()) {
            list.append(setupServiceNames.at(i));
        }
    }

    return list;
}

void SetupServicesPage::allowServices(const QStringList &serviceNames)
{
    QStringList failedNames;

    for (const QString &serviceName : serviceNames) {
        if (isServiceAllowed(serviceApp(serviceName)))
            continue;

        const QString appPath = FileUtil::svcHostServicePath(serviceName);

        if (!confAppManager()->addOrUpdateAppPath(appPath, App::ActionAllow)) {
            failedNames.append(serviceName);
        }
    }

    if (!failedNames.isEmpty()) {
        windowManager()->showErrorBox(
                tr("Cannot allow the services: %1").arg(failedNames.join(", ")));
    }
}

void SetupServicesPage::trackServices(const QStringList &serviceNames)
{
    bool restartRequired = false;

    for (const ServiceInfo &info : ServiceInfoManager::servicesToTrack(loadSetupServices())) {
        if (!serviceNames.contains(info.serviceName, Qt::CaseInsensitive))
            continue;

        serviceInfoManager()->trackService(info.serviceName);

        // The running service's process doesn't have the changes
        restartRequired |= info.hasProcess;
    }

    if (restartRequired) {
        windowManager()->showInfoBox(
                tr("Please restart the computer to give the basic services their own processes."));
    }
}

QStringList SetupServicesPage::hintTexts() const
{
    // Sync with setupServiceNames
    return {
        tr("Finds the addresses of the host names for the programs. When it's blocked, the sites "
           "don't open."),
        tr("Gets the computer's network address from the router. When it's blocked, the network "
           "connection may be lost."),
        tr("Checks the Internet access. When it's blocked, Windows and some programs may take the "
           "computer as offline."),
        tr("Synchronizes the computer's clock. With a wrong time the secure connections fail."),
        tr("Checks the certificates of the sites and the signatures of the programs, updating the "
           "lists of the trusted and revoked ones."),
    };
}
