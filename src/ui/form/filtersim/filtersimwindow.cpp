#include "filtersimwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confrulemanager.h>
#include <conf/confzonemanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/selector/protocolselector.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connlistmodel.h>
#include <user/iniuser.h>
#include <util/fileutil.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/actionrange.h>
#include <util/net/netformatutil.h>
#include <util/net/profilerange.h>
#include <util/stringutil.h>
#include <util/variantutil.h>
#include <util/window/widgetwindowstatewatcher.h>

#include "filtersimcontroller.h"

using namespace Fort;

namespace {

inline constexpr int PORT_MAX = 65535;

inline constexpr int SIMULATE_DELAY_MSEC = 150;

const QSize resultIconSize(16, 16);

QComboBox *createFixedComboBox()
{
    auto c = ControlUtil::createComboBox();
    c->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return c;
}

QSpinBox *createPortSpinBox()
{
    auto c = ControlUtil::createSpinBox();
    c->setRange(0, PORT_MAX);
    return c;
}

QLayout *createIpPortLayout(QWidget *editIp, QWidget *labelPort, QWidget *spinPort)
{
    editIp->setMaximumWidth(200);

    auto layout = new QHBoxLayout();
    layout->addWidget(editIp, 1);
    layout->addSpacing(10);
    layout->addWidget(labelPort);
    layout->addSpacing(10);
    layout->addWidget(spinPort);
    layout->addStretch();

    return layout;
}

// Sync with the File Changed combo's items: the file's, No, Yes, Unverified
enum FileChangedIndex : qint8 {
    FileChangedOfFile = 0,
    FileChangedNo,
    FileChangedYes,
    FileChangedUnverified,
};

int fileChangedIndex(const FilterSimConn &simConn)
{
    if (simConn.fileUnverified.value_or(false))
        return FileChangedUnverified;

    if (!simConn.fileChanged)
        return FileChangedOfFile;

    return *simConn.fileChanged ? FileChangedYes : FileChangedNo;
}

void setFileChangedByIndex(FilterSimConn &simConn, int index)
{
    if (index <= FileChangedOfFile)
        return;

    simConn.fileChanged = (index == FileChangedYes);
    simConn.fileUnverified = (index == FileChangedUnverified);
}

bool isFileCheckGiven(const FilterSimConn &simConn)
{
    return simConn.publisherId || simConn.fileChanged || simConn.fileUnverified;
}

QLabel *createResultLabel()
{
    auto c = ControlUtil::createLabel();
    c->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return c;
}

QLabel *createNoteLabel()
{
    auto c = ControlUtil::createWordWrapLabel();
    c->setVisible(false);
    return c;
}

void setNoteText(QLabel *c, const QString &text)
{
    c->setText(text);
    c->setVisible(!text.isEmpty());
}

QString resultIconPath(DriverCommon::ConnFilterResult result)
{
    // Sync with enum DriverCommon::ConnFilterResult
    const QStringList iconPaths = {
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ALLOW),
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_BLOCK),
        ActionRange::actionTypeIconPath(FORT_RULE_FILTER_ACTION_ASK),
        ":/icons/road_sign.png",
    };

    return iconPaths.value(result);
}

QString resultText(DriverCommon::ConnFilterResult result)
{
    // Sync with enum DriverCommon::ConnFilterResult
    const QStringList texts = {
        ConnListModel::actionText(/*blocked=*/false),
        ConnListModel::actionText(/*blocked=*/true),
        FilterSimWindow::tr("Ask to Connect"),
        FilterSimWindow::tr("Ignored: other firewalls decide"),
    };

    return texts.value(result);
}

// E.g. "Allow (Proxy: Tor)"
QString actionText(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    const auto route = conn.proxied ? ConnListModel::ProxyRouteProxied
                                    : ConnListModel::directProxyRoute(simConn.appPath,
                                              conn.ip_proto, conn.remote_port, conn.is_local_net);

    const QString details = (conn.proxy_id != 0)
            ? ConnListModel::proxyText(conn.proxy_id, route, FortConnReason(conn.reason))
            : QString();

    return StringUtil::textWithDetails(resultText(simConn.result), details);
}

// E.g. "Rule (Terminating Rule)"
QString reasonText(const FilterSimConn &simConn)
{
    if (simConn.hostNameResult == FilterSimConn::HostNameBlocked) {
        return FilterSimWindow::tr("Block Zone of the DNS Forwarder");
    }

    const FORT_CONF_META_CONN &conn = simConn.conn;

    const auto reason = FortConnReason(conn.reason);

    const QString details = conn.act.terminated
            ? ConnListModel::terminatedText()
            : ConnListModel::proxyBlockedText(reason, conn.ip_proto, conn.remote_port, conn.isIPv6);

    return StringUtil::textWithDetails(ConnListModel::reasonText(reason), details);
}

// E.g. "Top Rule → Sub-Rule → Filtered Rule"
QString ruleText(const FilterSimConn &simConn)
{
    const quint16 ruleId = simConn.conn.rule_id;
    if (ruleId == 0)
        return {};

    const QStringList names =
            confRuleManager()->ruleNamesByIds(RuleSetList { ruleId } + simConn.subRuleIds());

    return names.join(QString(" %1 ").arg(QChar(0x2192)));
}

QString zoneText(quint8 zoneId)
{
    return (zoneId != 0) ? confZoneManager()->zoneNameById(zoneId) : QString();
}

QString hostNameNoteText(FilterSimConn::HostNameResult hostNameResult)
{
    switch (hostNameResult) {
    case FilterSimConn::HostNameMatched:
        return FilterSimWindow::tr("The IP is of the names, which the DNS Forwarder matches the"
                                   " host name by now. The canonical names and the HTTPS records'"
                                   " targets of its answer aren't known here.");
    case FilterSimConn::HostNameBlocked:
        return FilterSimWindow::tr("The DNS Forwarder doesn't resolve the host name.");
    case FilterSimConn::HostNameNoForwarder:
        return FilterSimWindow::tr("The system's DNS queries aren't sent to the DNS Forwarder: the"
                                   " driver doesn't get the names' addresses.");
    default:
        return {};
    }
}

QString hostNoteText(const FilterSimConn &simConn)
{
    if (simConn.hostDependent) {
        return FilterSimWindow::tr("The driver's result may differ: it depends on the host names of"
                                   " the remote IP (the host() filters and the Hosts Zones). Enter"
                                   " the Host Name to simulate them.");
    }

    return hostNameNoteText(simConn.hostNameResult);
}

QString fileNoteText(const FilterSimConn &simConn)
{
    if (!simConn.fileChecked) {
        return isFileCheckGiven(simConn)
                ? FilterSimWindow::tr("The Publisher and File Changed aren't taken into account:"
                                      " the driver doesn't check the file in this case.")
                : QString();
    }

    if (simConn.conn.file_unknown) {
        return FilterSimWindow::tr("The file is being checked: simulate again to get the result by"
                                   " its check.");
    }

    return {};
}

// E.g. "Publisher (Changed)"
QString fileText(const FilterSimConn &simConn)
{
    if (!simConn.fileChecked) {
        return FilterSimWindow::tr("Not checked");
    }

    if (simConn.conn.file_unknown) {
        return FilterSimWindow::tr("Not checked yet");
    }

    const FORT_APP_FILE &file = simConn.file;

    if (file.unverified) {
        return FilterSimWindow::tr("Unverified");
    }

    const QString publisher = (file.publisher_id != 0)
            ? confPublisherManager()->publisherTextById(file.publisher_id)
            : FilterSimWindow::tr("No publisher");

    return StringUtil::textWithDetails(
            publisher, file.changed ? FilterSimWindow::tr("Changed") : QString());
}

QString appNameById(quint32 appId)
{
    const App app = confAppManager()->appById(appId);

    // The name may be empty, e.g. till the App's info is looked up
    return !app.appName.isEmpty() ? app.appName : StringUtil::firstLine(app.appOriginPath);
}

// A trusted publisher's file is found without a Program
QString foundAppText(const FilterSimConn &simConn)
{
    const quint32 appId = simConn.conn.app.data.app_id;
    if (appId != 0) {
        return appNameById(appId);
    }

    return FilterSimWindow::tr("Trusted publisher: %1")
            .arg(confPublisherManager()->publisherTextById(simConn.file.publisher_id));
}

// E.g. "Program (Rejected)"
QString appText(const FilterSimConn &simConn)
{
    if (simConn.conn.app.data.flags.found) {
        return foundAppText(simConn);
    }

    if (simConn.rejectedAppId == 0) {
        return FilterSimWindow::tr("Not found");
    }

    return StringUtil::textWithDetails(
            appNameById(simConn.rejectedAppId), FilterSimWindow::tr("Rejected"));
}
}

FilterSimWindow::FilterSimWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new FilterSimController(this))
{
    setupUi();
    setupController();

    setupFormWindow();
}

QString FilterSimWindow::iniGroup() const
{
    return IniUser::filterSimWindowGroup();
}

void FilterSimWindow::initialize(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    m_editAppPath->setText(simConn.appPath);
    m_editInheritAppPath->setText(simConn.inheritAppPath);

    const int publisherIndex =
            simConn.publisherId ? m_comboPublisher->findData(int(*simConn.publisherId)) : 0;
    m_comboPublisher->setCurrentIndex(qMax(publisherIndex, 0));
    m_comboFileChanged->setCurrentIndex(fileChangedIndex(simConn));

    m_comboDirection->setCurrentIndex(conn.inbound ? 0 : 1);
    m_protocolSelector->setProtocol(conn.ip_proto);
    m_editRemoteIp->setText(NetFormatUtil::ipToText(conn.remote_ip, conn.isIPv6));
    m_spinRemotePort->setValue(conn.remote_port);
    m_editHostName->setText(simConn.hostName);
    m_editLocalIp->setText(NetFormatUtil::ipToText(conn.local_ip, conn.isIPv6));
    m_spinLocalPort->setValue(conn.local_port);
    m_cbLoopback->setChecked(conn.is_loopback);
    m_cbDnsForwarder->setChecked(conn.is_fort_service);

    simulateConn();
}

void FilterSimWindow::saveWindowState(bool /*wasVisible*/)
{
    saveIniWindowGeometry();

    confManager()->saveIniUser();
}

void FilterSimWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(600, 500));
}

void FilterSimWindow::setupController()
{
    connect(ctrl(), &FilterSimController::retranslateUi, this, &FilterSimWindow::retranslateUi);

    connect(confPublisherManager(), &ConfPublisherManager::publishersChanged, this,
            &FilterSimWindow::retranslateComboPublisher);

    emit ctrl()->retranslateUi();
}

void FilterSimWindow::retranslateUi()
{
    this->unsetLocale();

    m_gbConn->setTitle(tr("Connection"));
    m_labelAppPath->setText(tr("Program Path:"));
    m_btSelectFile->setToolTip(tr("Select File"));
    m_labelInheritAppPath->setText(tr("Inherited From:"));
    m_editInheritAppPath->setPlaceholderText(tr("Program with \"Rules inheritance\""));
    m_labelPublisher->setText(tr("Publisher:"));
    m_comboPublisher->setToolTip(tr("The publisher of the process's file. By default it's of the"
                                    " file's signature, as the Service checks it."));
    retranslateComboPublisher();
    m_labelFileChanged->setText(tr("File Changed:"));
    m_comboFileChanged->setToolTip(tr("Whether the process's file differs from its Program's"
                                      " snapshot or can't be verified (e.g. it's open for"
                                      " writing). By default it's checked as by the Service."));
    retranslateComboFileChanged();
    m_labelDirection->setText(tr("Direction:"));
    retranslateComboDirection();
    m_labelProtocol->setText(tr("Protocol:"));
    m_protocolSelector->retranslateUi();
    m_labelRemoteIp->setText(tr("Remote IP:"));
    m_labelRemotePort->setText(tr("Port:"));
    m_labelHostName->setText(tr("Host Name:"));
    m_editHostName->setPlaceholderText(tr("Unknown"));
    m_editHostName->setToolTip(tr("The name, which the program resolved to the remote IP:\n"
                                  "the IP is of the host() filters' and the Hosts Zones' names,\n"
                                  "which the DNS Forwarder matches the name by."));
    m_labelLocalIp->setText(tr("Local IP:"));
    m_editLocalIp->setPlaceholderText(tr("Any"));
    m_labelLocalPort->setText(tr("Port:"));
    m_cbLoopback->setText(tr("Loopback"));
    m_cbLoopback->setToolTip(tr("The connection to an address of this computer.\n"
                                "The addresses 127.0.0.0/8 and ::1 are always loopback."));
    m_cbDnsForwarder->setText(tr("DNS Forwarder"));
    m_cbDnsForwarder->setToolTip(tr("The connection of Fort Firewall's Service, allowed while DNS"
                                    " is filtered.\n"
                                    "Without the Service it's filtered as the other programs'"
                                    " ones."));
    m_labelProfile->setText(tr("Network Profile:"));
    retranslateComboProfile();
    m_btSimulate->setText(tr("Simulate"));
    m_gbResult->setTitle(tr("Result"));
    m_labelAction->setText(tr("Action:"));
    m_labelReason->setText(tr("Reason:"));
    m_labelRule->setText(tr("Rule:"));
    m_labelZone->setText(tr("Zone:"));
    m_labelFile->setText(tr("File:"));
    m_labelProgram->setText(tr("Program:"));

    updateResult();

    this->setWindowTitle(tr("Filter Simulator"));
}

void FilterSimWindow::retranslateComboPublisher()
{
    const QVariant publisherId = m_comboPublisher->currentData();

    m_comboPublisher->clear();
    m_comboPublisher->addItem(tr("The File's"));
    m_comboPublisher->addItem(tr("None"), 0);

    const auto publishers = confPublisherManager()->publishers();

    for (const Publisher &publisher : publishers) {
        m_comboPublisher->addItem(
                confPublisherManager()->publisherText(publisher), int(publisher.publisherId));
    }

    const int index = publisherId.isValid() ? m_comboPublisher->findData(publisherId) : 0;
    m_comboPublisher->setCurrentIndex(qMax(index, 0));
}

void FilterSimWindow::retranslateComboFileChanged()
{
    const QStringList list = { tr("The File's"), tr("No"), tr("Yes"), tr("Unverified") };

    const int currentIndex = qMax(m_comboFileChanged->currentIndex(), 0);

    ControlUtil::setComboBoxTexts(m_comboFileChanged, list, currentIndex);
}

void FilterSimWindow::retranslateComboDirection()
{
    const QStringList list = { tr("Inbound"), tr("Outbound") };

    // Outbound by default
    const int index = m_comboDirection->currentIndex();
    const int currentIndex = (index < 0) ? 1 : index;

    ControlUtil::setComboBoxTexts(m_comboDirection, list, currentIndex);

    ControlUtil::setComboBoxIcons(m_comboDirection,
            { ConnListModel::directionIconPath(/*inbound=*/true),
                    ConnListModel::directionIconPath(/*inbound=*/false) });
}

void FilterSimWindow::retranslateComboProfile()
{
    const int currentIndex = qMax(m_comboProfile->currentIndex(), 0);

    ControlUtil::setComboBoxTexts(m_comboProfile, ProfileRange::profileTexts(), currentIndex);
}

void FilterSimWindow::setupUi()
{
    // Connection
    m_gbConn = new QGroupBox();
    m_gbConn->setLayout(setupConnLayout());

    // Simulate
    m_btSimulate = ControlUtil::createButton(":/icons/play.png", [&] { simulateConn(); });
    m_btSimulate->setObjectName("btSimulate");

    // Result
    m_gbResult = new QGroupBox();
    m_gbResult->setLayout(setupResultLayout());

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(m_gbConn);
    layout->addWidget(m_btSimulate, 0, Qt::AlignCenter);
    layout->addWidget(m_gbResult);
    layout->addStretch();

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumWidth(500);
}

QLayout *FilterSimWindow::setupConnLayout()
{
    auto layout = new QFormLayout();
    layout->setHorizontalSpacing(10);

    // Program Path
    auto appPathLayout = setupAppPathLayout();

    layout->addRow("Program Path:", appPathLayout);
    m_labelAppPath = ControlUtil::formRowLabel(layout, appPathLayout);

    // Inherited From
    m_editInheritAppPath = new LineEdit();
    m_editInheritAppPath->setObjectName("editInheritAppPath");
    m_editInheritAppPath->setMaxLength(1024);

    connect(m_editInheritAppPath, &QLineEdit::returnPressed, this, &FilterSimWindow::simulateConn);

    layout->addRow("Inherited From:", m_editInheritAppPath);
    m_labelInheritAppPath = ControlUtil::formRowLabel(layout, m_editInheritAppPath);

    // Publisher & File Changed
    auto fileLayout = setupFileLayout();

    layout->addRow("Publisher:", fileLayout);
    m_labelPublisher = ControlUtil::formRowLabel(layout, fileLayout);

    // Direction
    m_comboDirection = createFixedComboBox();
    m_comboDirection->setObjectName("comboDirection");
    m_comboDirection->setFixedWidth(110); // as the Protocol's combo

    layout->addRow("Direction:", m_comboDirection);
    m_labelDirection = ControlUtil::formRowLabel(layout, m_comboDirection);

    // Protocol
    m_protocolSelector = new ProtocolSelector();
    m_protocolSelector->setObjectName("protocolSelector");
    m_protocolSelector->setProtocol(6); // TCP

    layout->addRow("Protocol:", m_protocolSelector);
    m_labelProtocol = ControlUtil::formRowLabel(layout, m_protocolSelector);

    // Remote IP & Port
    auto remoteLayout = setupRemoteLayout();

    layout->addRow("Remote IP:", remoteLayout);
    m_labelRemoteIp = ControlUtil::formRowLabel(layout, remoteLayout);

    // Host Name
    setupHostName();

    layout->addRow("Host Name:", m_editHostName);
    m_labelHostName = ControlUtil::formRowLabel(layout, m_editHostName);

    // Local IP & Port
    auto localLayout = setupLocalLayout();

    layout->addRow("Local IP:", localLayout);
    m_labelLocalIp = ControlUtil::formRowLabel(layout, localLayout);

    // Loopback
    m_cbLoopback = new QCheckBox();
    m_cbLoopback->setObjectName("cbLoopback");

    layout->addRow(QString(), m_cbLoopback);

    // DNS Forwarder
    m_cbDnsForwarder = new QCheckBox();
    m_cbDnsForwarder->setObjectName("cbDnsForwarder");

    layout->addRow(QString(), m_cbDnsForwarder);

    // Network Profile
    m_comboProfile = createFixedComboBox();
    m_comboProfile->setObjectName("comboProfile");
    m_comboProfile->setMinimumWidth(110);

    layout->addRow("Network Profile:", m_comboProfile);
    m_labelProfile = ControlUtil::formRowLabel(layout, m_comboProfile);

    return layout;
}

QLayout *FilterSimWindow::setupAppPathLayout()
{
    // Path
    m_editAppPath = new LineEdit();
    m_editAppPath->setObjectName("editAppPath");
    m_editAppPath->setMaxLength(1024);

    connect(m_editAppPath, &QLineEdit::returnPressed, this, &FilterSimWindow::simulateConn);

    // Select File
    m_btSelectFile = ControlUtil::createIconToolButton(":/icons/folder.png", [&] {
        const auto filePath = DialogUtil::getOpenFileName(m_labelAppPath->text(),
                m_editAppPath->text(), tr("Programs (*.exe);;All files (*.*)"));

        if (!filePath.isEmpty()) {
            m_editAppPath->setText(FileUtil::toNativeSeparators(filePath));
        }
    });
    m_btSelectFile->setObjectName("btSelectFile");

    auto layout = new QHBoxLayout();
    layout->addWidget(m_editAppPath);
    layout->addWidget(m_btSelectFile);

    return layout;
}

QLayout *FilterSimWindow::setupFileLayout()
{
    // Publisher
    m_comboPublisher = createFixedComboBox();
    m_comboPublisher->setObjectName("comboPublisher");
    m_comboPublisher->setMinimumWidth(110);

    // File Changed
    m_labelFileChanged = ControlUtil::createLabel();

    m_comboFileChanged = createFixedComboBox();
    m_comboFileChanged->setObjectName("comboFileChanged");
    m_comboFileChanged->setMinimumWidth(110);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_comboPublisher);
    layout->addSpacing(10);
    layout->addWidget(m_labelFileChanged);
    layout->addSpacing(10);
    layout->addWidget(m_comboFileChanged);
    layout->addStretch();

    return layout;
}

QLayout *FilterSimWindow::setupRemoteLayout()
{
    // IP
    m_editRemoteIp = new LineEdit();
    m_editRemoteIp->setObjectName("editRemoteIp");
    m_editRemoteIp->setMaxLength(64);
    m_editRemoteIp->setClearButtonEnabled(true);

    connect(m_editRemoteIp, &QLineEdit::returnPressed, this, &FilterSimWindow::simulateConn);

    // Port
    m_labelRemotePort = ControlUtil::createLabel();

    m_spinRemotePort = createPortSpinBox();
    m_spinRemotePort->setObjectName("spinRemotePort");
    m_spinRemotePort->setValue(443);

    return createIpPortLayout(m_editRemoteIp, m_labelRemotePort, m_spinRemotePort);
}

void FilterSimWindow::setupHostName()
{
    m_editHostName = new LineEdit();
    m_editHostName->setObjectName("editHostName");
    m_editHostName->setMaxLength(253);
    m_editHostName->setMaximumWidth(200); // as the IPs' fields
    m_editHostName->setClearButtonEnabled(true);

    connect(m_editHostName, &QLineEdit::returnPressed, this, &FilterSimWindow::simulateConn);
}

QLayout *FilterSimWindow::setupLocalLayout()
{
    // IP
    m_editLocalIp = new LineEdit();
    m_editLocalIp->setObjectName("editLocalIp");
    m_editLocalIp->setMaxLength(64);
    m_editLocalIp->setClearButtonEnabled(true);

    connect(m_editLocalIp, &QLineEdit::returnPressed, this, &FilterSimWindow::simulateConn);

    // Port
    m_labelLocalPort = ControlUtil::createLabel();

    m_spinLocalPort = createPortSpinBox();
    m_spinLocalPort->setObjectName("spinLocalPort");

    return createIpPortLayout(m_editLocalIp, m_labelLocalPort, m_spinLocalPort);
}

QLayout *FilterSimWindow::setupResultLayout()
{
    auto layout = new QFormLayout();
    layout->setHorizontalSpacing(10);

    // Action
    auto actionLayout = setupResultActionLayout();

    layout->addRow("Action:", actionLayout);
    m_labelAction = ControlUtil::formRowLabel(layout, actionLayout);

    // Reason
    m_resultReason = createResultLabel();

    layout->addRow("Reason:", m_resultReason);
    m_labelReason = ControlUtil::formRowLabel(layout, m_resultReason);

    // Rule
    m_resultRule = createResultLabel();

    layout->addRow("Rule:", m_resultRule);
    m_labelRule = ControlUtil::formRowLabel(layout, m_resultRule);

    // Zone
    m_resultZone = createResultLabel();

    layout->addRow("Zone:", m_resultZone);
    m_labelZone = ControlUtil::formRowLabel(layout, m_resultZone);

    // File
    m_resultFile = createResultLabel();

    layout->addRow("File:", m_resultFile);
    m_labelFile = ControlUtil::formRowLabel(layout, m_resultFile);

    // Program
    m_resultProgram = createResultLabel();

    layout->addRow("Program:", m_resultProgram);
    m_labelProgram = ControlUtil::formRowLabel(layout, m_resultProgram);

    // File Note
    m_resultFileNote = createNoteLabel();

    layout->addRow(m_resultFileNote);

    // Host Note
    m_resultHostNote = createNoteLabel();

    layout->addRow(m_resultHostNote);

    return layout;
}

QLayout *FilterSimWindow::setupResultActionLayout()
{
    m_iconAction = ControlUtil::createLabel();
    m_iconAction->setFixedSize(resultIconSize);

    m_resultAction = createResultLabel();
    m_resultAction->setFont(GuiUtil::fontBold());

    auto layout = new QHBoxLayout();
    layout->addWidget(m_iconAction);
    layout->addWidget(m_resultAction, 1);

    return layout;
}

void FilterSimWindow::simulateConn()
{
    // Clear the result for a moment to show that the simulation is run again
    m_simulated = false;
    clearResult();

    QTimer::singleShot(SIMULATE_DELAY_MSEC, this, &FilterSimWindow::simulateConnNow);
}

void FilterSimWindow::simulateConnNow()
{
    FilterSimConn simConn;

    m_simulated = fillSimConn(simConn) && ctrl()->simulateConn(simConn);
    m_simConn = simConn;

    updateResult();
}

bool FilterSimWindow::fillSimConn(FilterSimConn &simConn) const
{
    FORT_CONF_META_CONN &conn = simConn.conn;

    if (!fillConnAddresses(simConn))
        return false;

    conn.ip_proto = m_protocolSelector->protocol();
    conn.inbound = (m_comboDirection->currentIndex() == 0);
    conn.profile_id = m_comboProfile->currentIndex() + 1;
    conn.is_fort_service = m_cbDnsForwarder->isChecked();
    conn.local_port = m_spinLocalPort->value();
    conn.remote_port = m_spinRemotePort->value();

    // The Service doesn't see the user's network drives
    simConn.appPath = FileUtil::networkPath(m_editAppPath->text().trimmed());
    simConn.inheritAppPath = FileUtil::networkPath(m_editInheritAppPath->text().trimmed());

    fillConnFile(simConn);

    return true;
}

void FilterSimWindow::fillConnFile(FilterSimConn &simConn) const
{
    simConn.publisherId = VariantUtil::toOptional<quint16>(m_comboPublisher->currentData());
    setFileChangedByIndex(simConn, m_comboFileChanged->currentIndex());
}

bool FilterSimWindow::fillConnAddresses(FilterSimConn &simConn) const
{
    if (!simConn.setRemoteIp(m_editRemoteIp->text(), m_cbLoopback->isChecked())) {
        showInputError(tr("Invalid remote IP address"));
        return false;
    }

    if (!simConn.setHostName(m_editHostName->text())) {
        showInputError(tr("Invalid host name"));
        return false;
    }

    if (!simConn.setLocalIp(m_editLocalIp->text())) {
        showInputError(tr("Invalid local IP address"));
        return false;
    }

    return true;
}

void FilterSimWindow::updateResult()
{
    if (!m_simulated) {
        clearResult();
        return;
    }

    const FORT_CONF_META_CONN &conn = m_simConn.conn;

    m_iconAction->setPixmap(IconCache::pixmap(resultIconPath(m_simConn.result), resultIconSize));
    m_resultAction->setText(actionText(m_simConn));
    m_resultReason->setText(reasonText(m_simConn));
    m_resultRule->setText(ruleText(m_simConn));
    m_resultZone->setText(zoneText(conn.act.zone_id));
    m_resultFile->setText(fileText(m_simConn));
    m_resultProgram->setText(appText(m_simConn));

    updateResultNotes();
}

void FilterSimWindow::updateResultNotes()
{
    setNoteText(m_resultFileNote, fileNoteText(m_simConn));
    setNoteText(m_resultHostNote, hostNoteText(m_simConn));
}

void FilterSimWindow::clearResult()
{
    m_iconAction->clear();
    m_resultAction->clear();
    m_resultReason->clear();
    m_resultRule->clear();
    m_resultZone->clear();
    m_resultFile->clear();
    m_resultProgram->clear();
    m_resultFileNote->setVisible(false);
    m_resultHostNote->setVisible(false);
}

void FilterSimWindow::showInputError(const QString &text) const
{
    windowManager()->showErrorBox(text, tr("Filter Simulator"));
}
