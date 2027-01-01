#include "suspiciousfilefield.h"

#include <QLabel>
#include <QLineEdit>

#include <appinfo/apppathchecker.h>
#include <appinfo/suspiciousfile.h>
#include <form/controls/controlutil.h>

SuspiciousFileField::SuspiciousFileField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void SuspiciousFileField::setFile(const AppPathChecker &pathChecker)
{
    m_filePath = pathChecker.path();
    m_isFileHidden = pathChecker.isFileHidden();

    retranslateUi();
}

void SuspiciousFileField::retranslateUi()
{
    const QString text = warningText();

    ControlUtil::updateLineText(m_lineReasons, text);
    m_lineReasons->setToolTip(m_filePath + '\n' + text); // the line's end may be clipped

    this->setVisible(!text.isEmpty());
}

void SuspiciousFileField::setupUi()
{
    auto iconAlert = ControlUtil::createIconLabel(":/icons/error.png", QSize(16, 16));

    // A long text is clipped: doesn't widen the window
    m_lineReasons = ControlUtil::createLineLabel();
    m_lineReasons->setObjectName("lineReasons");

    auto layout = ControlUtil::createHLayoutByWidgets({ iconAlert, m_lineReasons }, /*margin=*/0);

    this->setLayout(layout);

    // Shown by the file
    this->setVisible(false);
}

QString SuspiciousFileField::warningText() const
{
    const QString reasonsText = SuspiciousFile(m_filePath, m_isFileHidden).reasonsText();
    if (reasonsText.isEmpty())
        return {};

    const QString text =
            m_isChildProcess ? tr("Suspicious child process: %1") : tr("Suspicious: %1");

    return text.arg(reasonsText);
}
