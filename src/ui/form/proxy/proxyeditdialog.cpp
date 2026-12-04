#include "proxyeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <conf/confproxymanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/controls/plaintextedit.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/guiutil.h>

#include "proxiescontroller.h"

using namespace Fort;

ProxyEditDialog::ProxyEditDialog(ProxiesController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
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
    m_cbRemoteDns->setChecked(m_proxy.remoteDns);

    initializeFocus();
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
    m_cbRemoteDns->setText(tr("Remote DNS"));
    m_cbRemoteDns->setToolTip(
            tr("Send the proxy the host's name instead of its IP address, when the name is known"));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Proxy"));
}

void ProxyEditDialog::setupController()
{
    connect(ctrl(), &ProxiesController::retranslateUi, this, &ProxyEditDialog::retranslateUi);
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
    this->setWindowIcon(GuiUtil::overlayIcon(":/icons/fort.png", ":/icons/link.png"));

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
    // Proxy Local Addresses
    m_cbProxyLocals = new QCheckBox();
    m_cbProxyLocals->setObjectName("cbProxyLocals");

    // Remote DNS
    m_cbRemoteDns = new QCheckBox();
    m_cbRemoteDns->setObjectName("cbRemoteDns");

    auto layout = new QVBoxLayout();
    layout->addWidget(m_cbProxyLocals);
    layout->addWidget(m_cbRemoteDns);

    return layout;
}

QLayout *ProxyEditDialog::setupButtons()
{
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
    layout->addWidget(m_btOk, 1, Qt::AlignRight);
    layout->addWidget(m_btCancel);

    return layout;
}

bool ProxyEditDialog::checkFields()
{
    if (m_editName->text().isEmpty()) {
        m_editName->setFocus();
        return false;
    }

    if (m_editHost->text().trimmed().isEmpty()) {
        m_editHost->setFocus();
        return false;
    }

    if (m_spinPort->value() == 0) {
        m_spinPort->setFocus();
        return false;
    }

    return true;
}

bool ProxyEditDialog::save()
{
    if (!checkFields())
        return false;

    Proxy proxy;
    fillProxy(proxy);

    // Add new proxy
    if (isEmpty()) {
        return ctrl()->addOrUpdateProxy(proxy);
    }

    // Edit selected proxy
    return saveProxy(proxy);
}

bool ProxyEditDialog::saveProxy(Proxy &proxy)
{
    if (!proxy.isOptionsEqual(m_proxy)) {
        proxy.proxyId = m_proxy.proxyId;

        return ctrl()->addOrUpdateProxy(proxy);
    }

    if (!proxy.isNameEqual(m_proxy)) {
        return ctrl()->updateProxyName(m_proxy.proxyId, proxy.name);
    }

    return true;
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
    proxy.remoteDns = m_cbRemoteDns->isChecked();
}
