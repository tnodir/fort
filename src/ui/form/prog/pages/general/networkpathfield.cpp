#include "networkpathfield.h"

#include <QLabel>

#include <form/controls/controlutil.h>
#include <util/fileutil.h>

NetworkPathField::NetworkPathField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void NetworkPathField::setPathText(const QString &text)
{
    m_drive.clear();
    m_networkName.clear();

    const auto lines = text.split('\n');
    for (const QString &line : lines) {
        const QString path = line.trimmed();

        m_networkName = FileUtil::drivePathNetworkName(path);

        if (!m_networkName.isEmpty()) {
            m_drive = path.left(2);
            break;
        }
    }

    retranslateUi();

    this->setVisible(!m_networkName.isEmpty());
}

void NetworkPathField::retranslateUi()
{
    m_labelWarning->setText(tr("Network drive's programs are found by the network path only:\n"
                               "enter %1 instead of %2")
                    .arg(m_networkName, m_drive));
}

void NetworkPathField::setupUi()
{
    m_labelWarning = ControlUtil::createLabel();
    m_labelWarning->setObjectName("labelNetworkPath");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { ControlUtil::createWarning(m_labelWarning) }, /*margin=*/0);

    this->setLayout(layout);

    // Shown by the path's text
    this->setVisible(false);
}
