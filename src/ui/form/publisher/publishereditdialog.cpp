#include "publishereditdialog.h"

#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QStringListModel>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/listview.h>
#include <form/dialog/dialogsizekeeper.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connlistmodel.h>
#include <user/iniuser.h>
#include <util/iconutil.h>

#include "publisherscontroller.h"

using namespace Fort;

PublisherEditDialog::PublisherEditDialog(PublishersController *ctrl, QWidget *parent) :
    QDialog(parent), m_ctrl(ctrl), m_rootsModel(new QStringListModel(this))
{
    setupUi();
    setupController();
}

void PublisherEditDialog::initialize(const Publisher &publisher)
{
    m_publisher = publisher;
    m_removedRoots.clear();

    retranslateUi();

    m_publisherName->setText(confPublisherManager()->publisherText(publisher));
    m_publisherName->setToolTip(publisher.subject);

    m_rootsModel->setStringList(publisher.roots);

    m_rootsView->setFocus();
}

void PublisherEditDialog::retranslateUi()
{
    this->unsetLocale();

    m_labelName->setText(tr("Publisher:"));
    m_labelRoots->setText(tr("Root Certificates:"));
    m_btRemoveRoot->setText(tr("Remove"));

    m_labelHint->setText(
            tr("The files signed by a removed root certificate aren't the publisher's anymore:"
               " its trust doesn't allow them, and the Programs with this publisher reject them"
               " (\"%1\").\n\n"
               "The built-in root certificates of Microsoft and the last one can't be removed.")
                    .arg(ConnListModel::reasonText(FORT_CONN_REASON_APP_PUBLISHER_MISMATCH)));

    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Edit Publisher"));
}

void PublisherEditDialog::setupController()
{
    connect(ctrl(), &PublishersController::retranslateUi, this,
            &PublisherEditDialog::retranslateUi);
}

void PublisherEditDialog::setupUi()
{
    // Main Layout
    auto layout = setupMainLayout();
    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Modality
    this->setWindowModality(Qt::WindowModal);

    // Icon
    this->setWindowIcon(IconUtil::overlayIcon(":/icons/fort.png", ":/icons/key.png"));

    // Help
    ControlUtil::setupHelpShortcut(this, "trusted-publishers");

    // Size Grip
    this->setSizeGripEnabled(true);

    // Size
    this->setMinimumWidth(500);
    new DialogSizeKeeper(this, IniUser::publisherEditDialogGroup());
}

QLayout *PublisherEditDialog::setupMainLayout()
{
    // Name
    auto nameLayout = setupNameLayout();

    // Roots
    auto rootsLayout = setupRootsLayout();

    // Hint
    m_labelHint = ControlUtil::createLabel();
    m_labelHint->setWordWrap(true);

    // OK/Cancel
    auto buttonsLayout = setupButtons();

    auto layout = new QVBoxLayout();
    layout->addLayout(nameLayout);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(rootsLayout, 1);
    layout->addWidget(m_labelHint);
    layout->addLayout(buttonsLayout);

    return layout;
}

QLayout *PublisherEditDialog::setupNameLayout()
{
    auto layout = new QFormLayout();

    m_publisherName = ControlUtil::createLabel();
    m_publisherName->setTextFormat(Qt::PlainText);
    m_publisherName->setWordWrap(true);

    layout->addRow("Publisher:", m_publisherName);
    m_labelName = ControlUtil::formRowLabel(layout, m_publisherName);

    return layout;
}

QLayout *PublisherEditDialog::setupRootsLayout()
{
    // Header
    m_labelRoots = ControlUtil::createLabel();

    m_btRemoveRoot =
            ControlUtil::createFlatToolButton(":/icons/delete.png", [&] { removeCurrentRoot(); });
    m_btRemoveRoot->setObjectName("btRemoveRoot");

    auto headerLayout = ControlUtil::createHLayoutByWidgets(
            { m_labelRoots, /*stretch*/ nullptr, m_btRemoveRoot });

    // Roots
    m_rootsView = new ListView();
    m_rootsView->setObjectName("rootsView");
    m_rootsView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rootsView->setUniformItemSizes(true);
    m_rootsView->setAlternatingRowColors(true);

    m_rootsView->setModel(m_rootsModel);

    connect(m_rootsView, &ListView::currentIndexChanged, this,
            &PublisherEditDialog::updateRemoveRoot);

    auto layout = ControlUtil::createVLayout();
    layout->addLayout(headerLayout);
    layout->addWidget(m_rootsView, 1);

    return layout;
}

QLayout *PublisherEditDialog::setupButtons()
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

void PublisherEditDialog::updateRemoveRoot()
{
    const QString root = m_rootsView->currentIndex().data().toString();

    m_btRemoveRoot->setEnabled(!root.isEmpty() && m_publisher.isRootRemovable(root));
}

void PublisherEditDialog::removeCurrentRoot()
{
    const int row = m_rootsView->currentRow();

    m_removedRoots.append(m_publisher.roots.takeAt(row));
    m_rootsModel->removeRow(row);

    // The next row became the current one before the removal
    updateRemoveRoot();
}

bool PublisherEditDialog::save()
{
    return m_removedRoots.isEmpty()
            || ctrl()->removePublisherRoots(m_publisher.signer, m_removedRoots);
}
