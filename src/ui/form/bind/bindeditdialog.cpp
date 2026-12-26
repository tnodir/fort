#include "bindeditdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <form/dialog/dialogsizekeeper.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/iconutil.h>
#include <util/net/netadapter.h>
#include <util/net/netformatutil.h>

#include "bindscontroller.h"

namespace {

QString adapterItemText(const NetAdapter &adapter)
{
    if (!adapter.ip4List.isEmpty()) {
        return QString("%1 (%2)").arg(
                adapter.name, NetFormatUtil::ip4ToText(adapter.ip4List.first()));
    }

    if (!adapter.ip6List.isEmpty()) {
        return QString("%1 (%2)").arg(
                adapter.name, NetFormatUtil::ip6ToText(adapter.ip6List.first()));
    }

    return adapter.name;
}

}

BindEditDialog::BindEditDialog(BindsController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl)
{
    setupUi();
    setupController();
}

void BindEditDialog::initialize(const Bind &bind)
{
    m_bind = bind;

    retranslateUi();

    m_editName->setStartText(m_bind.name);
    m_cbBindUdp->setChecked(m_bind.bindUdp);

    updateAdapters();

    m_editName->setFocus();
}

void BindEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Name:"));

    m_labelAdapter->setText(tr("Network Interface:"));
    m_comboAdapter->setPlaceholderText(tr("Select the interface"));
    m_comboAdapter->setToolTip(
            tr("The interface of a VPN may be listed only while the VPN is connected."));

    m_cbBindUdp->setText(tr("Bind UDP"));
    m_labelUdpHint->setText(
            tr("Bind UDP: the programs' UDP goes by the interface to the local network too, "
               "and can't be sent to the localhost (127.0.0.1) from the same socket.\n"
               "An IPv6 socket that sends to IPv4 too goes by IPv6 only, or by IPv4 only if the "
               "interface has no IPv6.\n"
               "IPv6-only UDP sockets can't be opened if the interface has no IPv6.\n"
               "When off, the programs' UDP connections to the Internet are blocked."));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Interface"));
}

void BindEditDialog::setupController()
{
    connect(ctrl(), &BindsController::retranslateUi, this, &BindEditDialog::retranslateUi);
}

void BindEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/network_adapter.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "interfaces");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(500);
    new DialogSizeKeeper(this, IniUser::bindEditDialogGroup());
}

QLayout *BindEditDialog::setupMainLayout()
{
    // Fields
    auto fieldsLayout = setupFieldsLayout();

    // UDP Hint
    m_labelUdpHint = ControlUtil::createLabel();
    m_labelUdpHint->setWordWrap(true);

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(fieldsLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addWidget(m_cbBindUdp);
    layout->addWidget(m_labelUdpHint);
    layout->addStretch();
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *BindEditDialog::setupFieldsLayout()
{
    auto layout = new QFormLayout();

    // Name
    m_editName = new LineEdit();
    m_editName->setObjectName("editName");
    m_editName->setMaxLength(256);

    layout->addRow("Name:", m_editName);
    m_labelName = ControlUtil::formRowLabel(layout, m_editName);

    // Network Interface
    m_comboAdapter = ControlUtil::createComboBox();
    m_comboAdapter->setObjectName("comboAdapter");

    layout->addRow("Network Interface:", m_comboAdapter);
    m_labelAdapter = ControlUtil::formRowLabel(layout, m_comboAdapter);

    // Bind UDP
    m_cbBindUdp = new QCheckBox();
    m_cbBindUdp->setObjectName("cbBindUdp");

    return layout;
}

QLayout *BindEditDialog::setupButtons()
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
    layout->addStretch();
    layout->addWidget(m_btOk);
    layout->addWidget(m_btCancel);

    return layout;
}

void BindEditDialog::updateAdapters()
{
    const QVector<NetAdapter> adapters = NetAdapter::systemAdapters();

    m_comboAdapter->clear();

    for (const NetAdapter &adapter : adapters) {
        m_comboAdapter->addItem(adapterItemText(adapter), adapter.guid);
    }

    const QString &guid = m_bind.adapterGuid;

    if (!guid.isEmpty() && NetAdapter::byGuid(adapters, guid).isNull()) {
        m_comboAdapter->addItem(tr("Not found: %1").arg(guid), guid);
    }

    // None for a new bind
    m_comboAdapter->setCurrentIndex(guid.isEmpty()
                    ? -1
                    : m_comboAdapter->findData(guid, Qt::UserRole, Qt::MatchFixedString));
}

bool BindEditDialog::checkField(Bind::Field field)
{
    if (field == Bind::FieldNone)
        return true;

    // Sync with enum Bind::Field
    QWidget *const fieldWidgets[] = {
        m_editName,
        m_comboAdapter,
    };

    fieldWidgets[field]->setFocus();

    return false;
}

bool BindEditDialog::save()
{
    Bind bind;
    fillBind(bind);

    if (!checkField(bind.validate()))
        return false;

    if (!isEmpty() && bind.isEqual(m_bind))
        return true;

    return ctrl()->addOrUpdateBind(bind);
}

void BindEditDialog::fillBind(Bind &bind) const
{
    bind.bindUdp = m_cbBindUdp->isChecked();
    bind.bindId = m_bind.bindId;
    bind.name = m_editName->text();
    bind.adapterGuid = m_comboAdapter->currentData().toString();
}
