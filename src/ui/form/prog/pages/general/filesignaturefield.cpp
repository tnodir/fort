#include "filesignaturefield.h"

#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <form/publisher/publisherswindow.h>
#include <fortglobal.h>

using namespace Fort;

FileSignatureField::FileSignatureField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void FileSignatureField::setAppInfo(const AppInfo &appInfo)
{
    m_signStatus = appInfo.signStatus;
    m_signerName = appInfo.signerName;
    m_signerSubject = appInfo.signerSubject;
    m_signerRoot = Publisher::rootText(appInfo.signerRoot);
    m_publisher = appInfo.signPublisher();

    retranslateUi();

    m_iconSignature->setVisible(m_signStatus != AppInfo::SignNone);
    m_btAddPublisher->setVisible(!m_publisher.signer.isEmpty());
}

void FileSignatureField::retranslateUi()
{
    const QString toolTip = signatureToolTip();

    m_iconSignature->setEnabled(m_signStatus == AppInfo::SignValid); // else grayed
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

void FileSignatureField::addPublisherDialog()
{
    auto publishersDialog = PublishersWindow::showPublishersDialog(/*isSelect=*/false, this);

    publishersDialog->addFilePublisher(m_publisher);
}

QString FileSignatureField::signatureText() const
{
    if (m_signStatus == AppInfo::SignNone)
        return {};

    // Only a valid signature has the signer
    if (m_signerName.isEmpty()) {
        return AppInfo::signStatusText(m_signStatus);
    }

    return confPublisherManager()->isAnotherRoot(m_publisher)
            ? tr("%1 (another root)").arg(m_signerName)
            : m_signerName;
}

QString FileSignatureField::signatureToolTip() const
{
    if (m_signStatus == AppInfo::SignNone)
        return {};

    QStringList lines = { AppInfo::signStatusText(m_signStatus) };

    if (!m_signerSubject.isEmpty()) {
        lines.append(m_signerSubject);
    }

    if (!m_signerRoot.isEmpty()) {
        lines.append(tr("Root Certificate: %1").arg(m_signerRoot));
    }

    return lines.join('\n');
}
