#include "filesignaturefield.h"

#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <form/publisher/publisherswindow.h>
#include <fortglobal.h>

#include "virustotalfield.h"

using namespace Fort;

FileSignatureField::FileSignatureField(QWidget *parent) : QWidget(parent)
{
    setupUi();
    setupController();
}

void FileSignatureField::setAppInfo(const AppInfo &appInfo)
{
    m_appInfo = appInfo;

    retranslateUi();

    m_iconSignature->setVisible(appInfo.isSignChecked());
    m_btAddPublisher->setVisible(!appInfo.signPublisher().signer.isEmpty());
}

void FileSignatureField::retranslateUi()
{
    const QString toolTip = signatureToolTip(m_appInfo);

    m_iconSignature->setEnabled(m_appInfo.isSignValid()); // else grayed
    m_iconSignature->setToolTip(toolTip);

    ControlUtil::updateLineText(m_lineSignature, signatureText());
    m_lineSignature->setToolTip(toolTip);

    m_btAddPublisher->setToolTip(tr("Add the publisher…"));
}

void FileSignatureField::setupUi()
{
    m_iconSignature = ControlUtil::createIconLabel(":/icons/seal.png", QSize(16, 16));
    m_iconSignature->setObjectName("iconSignature");

    // A long text is clipped: doesn't widen the window
    m_lineSignature = ControlUtil::createLineLabel();
    m_lineSignature->setObjectName("lineSignature");

    m_btAddPublisher =
            ControlUtil::createIconToolButton(":/icons/key.png", [&] { addPublisherDialog(); });
    m_btAddPublisher->setObjectName("btAddPublisher");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_iconSignature, m_lineSignature, m_btAddPublisher }, /*margin=*/0);

    this->setLayout(layout);

    // Shown by the file's check
    m_iconSignature->setVisible(false);
    m_btAddPublisher->setVisible(false);
}

void FileSignatureField::setupController()
{
    // Another root is by the publishers
    connect(confPublisherManager(), &ConfPublisherManager::publishersChanged, this,
            &FileSignatureField::retranslateUi);
}

void FileSignatureField::addPublisherDialog()
{
    auto publishersDialog = PublishersWindow::showPublishersDialog(/*isSelect=*/false, this);

    publishersDialog->addFilePublisher(m_appInfo.signPublisher());
}

QString FileSignatureField::signatureText() const
{
    // A big file is hashed for seconds
    if (!m_appInfo.isSignChecked()) {
        return m_appInfo.isSignLookedUp ? VirusTotalField::tr("Checking…") : QString();
    }

    const QString &signerName = m_appInfo.signerName;

    // Only a valid signature has the signer
    if (signerName.isEmpty()) {
        return AppInfo::signStatusText(m_appInfo.signStatus);
    }

    return confPublisherManager()->isAnotherRoot(m_appInfo.signPublisher())
            ? tr("%1 (another root)").arg(signerName)
            : signerName;
}

QString FileSignatureField::signatureToolTip(const AppInfo &appInfo)
{
    if (!appInfo.isSignChecked())
        return {};

    QStringList lines = { AppInfo::signStatusText(appInfo.signStatus) };

    if (!appInfo.signerSubject.isEmpty()) {
        lines.append(appInfo.signerSubject);
    }

    const QString signerRoot = Publisher::rootText(appInfo.signerRoot);
    if (!signerRoot.isEmpty()) {
        lines.append(tr("Root Certificate: %1").arg(signerRoot));
    }

    return lines.join('\n');
}
