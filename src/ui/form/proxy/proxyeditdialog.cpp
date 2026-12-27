#include "proxyeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <conf/confproxymanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/controls/pushbutton.h>
#include <form/controls/selector/zonesselector.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/proxylistmodel.h>
#include <proxy/proxycheck.h>
#include <proxy/proxymanager.h>
#include <user/iniuser.h>
#include <util/iconutil.h>

#include "proxiescontroller.h"

using namespace Fort;

ProxyEditDialog::ProxyEditDialog(ProxiesController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
    setupProxyCheck();
}

void ProxyEditDialog::initialize(const Proxy &proxy)
{
    m_proxy = proxy;

    // The list's rows don't have the password
    if (!isEmpty()) {
        m_proxy.password = confProxyManager()->proxyPasswordById(proxy.proxyId);
    }

    retranslateUi();

    m_editName->setStartText(m_proxy.name);
    m_editNotes->setText(m_proxy.notes);
    m_comboType->setCurrentIndex(m_proxy.type);
    m_editHost->setText(m_proxy.host);
    m_spinPort->setValue(m_proxy.port);
    m_editUserName->setText(m_proxy.userName);
    m_editPassword->setText(m_proxy.password);
    m_cbProxyLocals->setChecked(m_proxy.proxyLocals);
    m_cbFilterLocalhost->setChecked(m_proxy.filterLocalhost);
    m_cbProxyIPv6->setChecked(m_proxy.proxyIPv6);
    m_btZones->setMask(m_proxy.zones.accept_mask);
    m_btZones->setUncheckedMask(m_proxy.zones.reject_mask);
    m_cbProxyUdp->setChecked(m_proxy.proxyUdp);
    m_cbProxyDns->setChecked(m_proxy.proxyDns);

    m_proxyCheck->stop();
    setCheckText({});

    initializeFocus();
}

void ProxyEditDialog::hideEvent(QHideEvent *event)
{
    QDialog::hideEvent(event);

    // Stop the check, but not on minimizing
    if (!event->spontaneous()) {
        m_proxyCheck->stop();
    }
}

void ProxyEditDialog::initializeFocus()
{
    m_editName->setFocus();
}

void ProxyEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Name:"));
    m_labelNotes->setText(tr("Notes:"));

    m_labelType->setText(tr("Type:"));
    m_labelHost->setText(tr("Host:"));
    m_labelPort->setText(tr("Port:"));
    m_labelUserName->setText(tr("User Name:"));
    m_labelPassword->setText(tr("Password:"));

    m_cbProxyLocals->setText(tr("Proxy local addresses"));
    m_cbProxyLocals->setToolTip(tr("Proxy the connections to the LAN addresses too"));

    m_cbFilterLocalhost->setText(tr("Filter Localhost"));
    m_cbFilterLocalhost->setToolTip(
            tr("Filter the Programs' connections to the Localhost by their rules,\n"
               "as the \"Filter Local Addresses\" option does.\n\n"
               "A Program connecting to itself needs a rule allowing the Localhost."));

    m_btZones->retranslateUi();
    m_btZones->menuButton()->setToolTip(
            tr("Proxy only to the checked Zones, not to the unchecked ones.\n"
               "The addresses of the Hosts Zones are known by the DNS Forwarder only."));

    m_cbProxyUdp->setText(tr("Proxy UDP"));
    m_cbProxyUdp->setToolTip(tr(
            "Proxy the UDP connections too (SOCKS5 only), else they're blocked.\n"
            "QUIC (UDP port 443) isn't proxied: it's blocked, the browsers fall back to TCP.\n"
            "On Windows 10 UDP from sockets connected by connect() isn't proxied: it's blocked"));

    m_cbProxyIPv6->setText(tr("Proxy IPv6"));
    m_cbProxyIPv6->setToolTip(tr("Proxy the IPv6 connections too, else they're blocked at once:\n"
                                 "the Programs fall back to IPv4, e.g. for a proxy without IPv6"));

    m_cbProxyDns->setText(tr("Proxy DNS"));
    m_cbProxyDns->setToolTip(tr("Send the Programs' DNS queries through the proxy (by TCP)\n"
                                "to the DNS Forwarder's upstream DNS servers.\n\n"
                                "Needs the DNS Forwarder with its upstream DNS servers."));

    m_btCheck->setText(tr("Check"));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Proxy"));
}

void ProxyEditDialog::setupController()
{
    connect(ctrl(), &ProxiesController::retranslateUi, this, &ProxyEditDialog::retranslateUi);
}

void ProxyEditDialog::setupProxyCheck()
{
    m_proxyCheck = new ProxyCheck(this);

    connect(m_proxyCheck, &ProxyCheck::finished, this, &ProxyEditDialog::onProxyCheckFinished);
}

void ProxyEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/link.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "proxies");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(500);
    new DialogSizeKeeper(this, IniUser::proxyEditDialogGroup());
}

QLayout *ProxyEditDialog::setupMainLayout()
{
    // Name
    auto nameLayout = setupNameLayout();

    // Proxy Server
    auto serverLayout = setupServerLayout();

    // Options
    auto optionsLayout = setupOptionsLayout();

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(nameLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(serverLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(optionsLayout);
    layout->addStretch();
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *ProxyEditDialog::setupNameLayout()
{
    auto layout = new QFormLayout();

    // Name
    m_editName = new LineEdit();
    m_editName->setObjectName("editName");
    m_editName->setMaxLength(256);

    layout->addRow("Name:", m_editName);
    m_labelName = ControlUtil::formRowLabel(layout, m_editName);

    // Notes
    m_editNotes = new PlainTextEdit();
    m_editNotes->setObjectName("editNotes");
    m_editNotes->setFixedHeight(40);

    layout->addRow("Notes:", m_editNotes);
    m_labelNotes = ControlUtil::formRowLabel(layout, m_editNotes);

    return layout;
}

QLayout *ProxyEditDialog::setupServerLayout()
{
    auto layout = new QFormLayout();

    // Type
    m_comboType = ControlUtil::createComboBox(Proxy::typeNames());
    m_comboType->setObjectName("comboType");
    m_comboType->setFixedWidth(110);

    layout->addRow("Type:", m_comboType);
    m_labelType = ControlUtil::formRowLabel(layout, m_comboType);

    // Host
    m_editHost = new QLineEdit();
    m_editHost->setObjectName("editHost");
    m_editHost->setMaxLength(256);

    layout->addRow("Host:", m_editHost);
    m_labelHost = ControlUtil::formRowLabel(layout, m_editHost);

    // Port
    m_spinPort = ControlUtil::createSpinBox();
    m_spinPort->setObjectName("spinPort");
    m_spinPort->setFixedWidth(110);
    m_spinPort->setRange(0, 65535);

    layout->addRow("Port:", m_spinPort);
    m_labelPort = ControlUtil::formRowLabel(layout, m_spinPort);

    // User Name
    m_editUserName = new QLineEdit();
    m_editUserName->setObjectName("editUserName");
    m_editUserName->setMaxLength(255);

    layout->addRow("User Name:", m_editUserName);
    m_labelUserName = ControlUtil::formRowLabel(layout, m_editUserName);

    // Password
    m_editPassword = new QLineEdit();
    m_editPassword->setObjectName("editPassword");
    m_editPassword->setMaxLength(255);
    m_editPassword->setEchoMode(QLineEdit::Password);

    layout->addRow("Password:", m_editPassword);
    m_labelPassword = ControlUtil::formRowLabel(layout, m_editPassword);

    return layout;
}

QLayout *ProxyEditDialog::setupOptionsLayout()
{
    // Proxy UDP
    m_cbProxyUdp = new QCheckBox();
    m_cbProxyUdp->setObjectName("cbProxyUdp");

    connect(m_comboType, &QComboBox::currentIndexChanged, this,
            &ProxyEditDialog::updateProxyUdpEnabled);

    // Proxy IPv6
    m_cbProxyIPv6 = new QCheckBox();
    m_cbProxyIPv6->setObjectName("cbProxyIPv6");

    // Proxy DNS
    m_cbProxyDns = new QCheckBox();
    m_cbProxyDns->setObjectName("cbProxyDns");

    // Proxy Local Addresses
    m_cbProxyLocals = new QCheckBox();
    m_cbProxyLocals->setObjectName("cbProxyLocals");

    // Filter Localhost
    m_cbFilterLocalhost = new QCheckBox();
    m_cbFilterLocalhost->setObjectName("cbFilterLocalhost");

    // Zones
    m_btZones = new ZonesSelector();
    m_btZones->setObjectName("btZones");
    m_btZones->setIsTristate(true);

    auto layout = ControlUtil::createVLayout();
    layout->addLayout(ControlUtil::createHLayoutByWidgets(
            { m_cbProxyUdp, m_cbProxyIPv6, m_cbProxyDns, m_cbProxyLocals, /*stretch*/ nullptr }));
    layout->addLayout(ControlUtil::createHLayoutByWidgets({ m_cbFilterLocalhost,
            ControlUtil::createVSeparator(), m_btZones, /*stretch*/ nullptr }));

    return layout;
}

QLayout *ProxyEditDialog::setupButtons()
{
    // Check
    m_btCheck = ControlUtil::createButton(":/icons/play.png", [&] { checkProxy(); });
    m_btCheck->setObjectName("btCheck");

    m_labelCheck = ControlUtil::createLabel();
    m_labelCheck->setWordWrap(true);

    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] {
        if (save()) {
            this->close();
        }
    });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Cancel
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");
    connect(m_btCancel, &QAbstractButton::clicked, this, &QWidget::close);

    auto layout = new QHBoxLayout();
    layout->addWidget(m_btCheck);
    layout->addWidget(m_labelCheck, 1);
    layout->addWidget(m_btOk);
    layout->addWidget(m_btCancel);

    return layout;
}

void ProxyEditDialog::updateProxyUdpEnabled()
{
    const bool isSocks5 = (ProxyType(m_comboType->currentIndex()) == ProxyTypeSocks5);

    m_cbProxyUdp->setEnabled(isSocks5);
}

bool ProxyEditDialog::checkField(Proxy::Field field)
{
    if (field == Proxy::FieldNone)
        return true;

    // Sync with enum Proxy::Field
    QWidget *const fieldWidgets[] = {
        m_editName,
        m_editHost,
        m_spinPort,
        m_editUserName,
        m_editPassword,
    };

    fieldWidgets[field]->setFocus();

    return false;
}

void ProxyEditDialog::checkProxy()
{
    Proxy proxy;
    fillProxy(proxy);

    // Without the name
    if (!checkField(proxy.validateServer()))
        return;

    setCheckText(tr("Checking..."));

    m_proxyCheck->start(proxy.toServer(), proxy.proxyUdp);
}

void ProxyEditDialog::onProxyCheckFinished(bool ok)
{
    if (ok) {
        setCheckText(proxyWorkingText());
        return;
    }

    const QString workingLine =
            m_proxyCheck->isTargetConnected() ? proxyWorkingText() + '\n' : QString();

    if (m_proxyCheck->isUdpRefused()) {
        setCheckText(
                workingLine + ProxyListModel::udpRefusedText(), ProxyListModel::udpRefusedHint());
        return;
    }

    setCheckText(workingLine + ProxyListModel::errorText(m_proxyCheck->errorMessage()));
}

QString ProxyEditDialog::proxyWorkingText() const
{
    return tr("Proxy is working, latency: %1 ms").arg(m_proxyCheck->latencyMsec());
}

void ProxyEditDialog::setCheckText(const QString &text, const QString &toolTip)
{
    m_labelCheck->setText(text);
    m_labelCheck->setToolTip(toolTip);
}

bool ProxyEditDialog::save()
{
    Proxy proxy;
    fillProxy(proxy);

    if (!checkField(proxy.validate()))
        return false;

    // Add new proxy
    if (isEmpty()) {
        return ctrl()->addOrUpdateProxy(proxy);
    }

    // Edit selected proxy
    return saveProxy(proxy);
}

bool ProxyEditDialog::saveProxy(Proxy &proxy)
{
    // The saving clears the proxy's errors: its failure or UDP refusal may be fixed on its side
    if (!proxy.isOptionsEqual(m_proxy) || hasProxyFailure()) {
        proxy.proxyId = m_proxy.proxyId;

        return ctrl()->addOrUpdateProxy(proxy);
    }

    if (!proxy.isNameEqual(m_proxy)) {
        return ctrl()->updateProxyName(m_proxy.proxyId, proxy.name);
    }

    return true;
}

bool ProxyEditDialog::hasProxyFailure() const
{
    const auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return false;

    const ProxyRelayProxyState state = proxyManager->status().proxyState(m_proxy.proxyId);

    return state.failed || state.udpRefused;
}

void ProxyEditDialog::fillProxy(Proxy &proxy) const
{
    proxy.name = m_editName->text();
    proxy.notes = m_editNotes->toPlainText();
    proxy.type = ProxyType(m_comboType->currentIndex());
    proxy.host = m_editHost->text().trimmed();
    proxy.port = quint16(m_spinPort->value());
    proxy.userName = m_editUserName->text();
    proxy.password = m_editPassword->text();
    proxy.proxyLocals = m_cbProxyLocals->isChecked();
    proxy.filterLocalhost = m_cbFilterLocalhost->isChecked();
    proxy.proxyIPv6 = m_cbProxyIPv6->isChecked();
    proxy.zones.accept_mask = m_btZones->mask();
    proxy.zones.reject_mask = m_btZones->uncheckedMask();
    proxy.proxyUdp = m_cbProxyUdp->isChecked();
    proxy.proxyDns = m_cbProxyDns->isChecked();
}
