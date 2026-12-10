#include "filesignaturefield.h"

#include <QLabel>

#include <conf/publisher.h>
#include <form/controls/controlutil.h>

namespace {

inline constexpr int rootShortLength = 8;

}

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

    retranslateUi();

    this->setVisible(m_signStatus != AppInfo::SignNone);
}

void FileSignatureField::retranslateUi()
{
    m_labelSignature->setText(signatureText());
    m_labelSignature->setToolTip(signatureToolTip());
}

void FileSignatureField::setupUi()
{
    m_labelSignature = ControlUtil::createLabel();
    m_labelSignature->setObjectName("labelSignature");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_labelSignature, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's check
    this->setVisible(false);
}

QString FileSignatureField::signatureText() const
{
    QString text = AppInfo::signStatusText(m_signStatus);

    if (!m_signerName.isEmpty()) {
        text = QString("%1: %2").arg(text, m_signerName);
    }

    if (!m_signerRoot.isEmpty()) {
        const QString rootShort = m_signerRoot.left(rootShortLength) + "…";

        text += ", " + tr("Root: %1").arg(rootShort);
    }

    return text;
}

QString FileSignatureField::signatureToolTip() const
{
    QStringList lines;

    if (!m_signerSubject.isEmpty()) {
        lines.append(m_signerSubject);
    }

    if (!m_signerRoot.isEmpty()) {
        lines.append(tr("Root Certificate: %1").arg(m_signerRoot));
    }

    return lines.join('\n');
}
