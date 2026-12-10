#include "filechangefield.h"

#include <QCheckBox>
#include <QLabel>

#include <appinfo/appinfo.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>

using namespace Fort;

namespace {

QString versionText(const QString &version)
{
    return !version.isEmpty() ? version : QString("?");
}

}

FileChangeField::FileChangeField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

AppFileSnapshot FileChangeField::fileSnapshot() const
{
    // The file isn't read
    if (m_file.hash.isEmpty()) {
        return m_snapshot;
    }

    const bool isTaken = m_snapshot.isEmpty() || m_cbAccept->isChecked();

    return isTaken ? m_file : m_snapshot;
}

void FileChangeField::initialize(bool accept)
{
    m_cbAccept->setChecked(accept);
}

void FileChangeField::setAppInfo(const AppInfo &appInfo, const AppFileSnapshot &snapshot)
{
    m_snapshot = snapshot;
    m_file = appInfo.fileSnapshot();

    retranslateLabelChange();

    this->setVisible(isFileChanged());
}

void FileChangeField::retranslateUi()
{
    m_cbAccept->setText(tr("Accept the change"));

    retranslateLabelChange();
}

void FileChangeField::setupUi()
{
    m_labelChange = ControlUtil::createLabel();
    m_labelChange->setObjectName("labelChange");

    m_cbAccept = ControlUtil::createCheckBox();

    auto layout =
            ControlUtil::createHLayoutByWidgets({ m_labelChange, m_cbAccept, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's change
    this->setVisible(false);
}

void FileChangeField::retranslateLabelChange()
{
    QStringList details;

    if (m_file.version != m_snapshot.version) {
        details.append(QString("%1 → %2").arg(
                versionText(m_snapshot.version), versionText(m_file.version)));
    }

    if (m_file.signer != m_snapshot.signer) {
        details.append(m_file.signer.isEmpty() ? tr("not signed") : tr("publisher changed"));
    }

    m_labelChange->setText(details.isEmpty() ? tr("File changed")
                                             : tr("File changed: %1").arg(details.join(", ")));
}

bool FileChangeField::isFileChanged() const
{
    if (m_snapshot.isEmpty() || m_file.hash.isEmpty())
        return false;

    const auto askMode = IniOptions::FileChangeAskMode(ini().fileChangeAskMode());

    return m_file.isChanged(m_snapshot, askMode);
}
