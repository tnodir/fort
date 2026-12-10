#include "filechangefield.h"

#include <QCheckBox>
#include <QLabel>

#include <appinfo/appinfo.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <util/dateutil.h>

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

AppFileSnapshot FileChangeField::fileSnapshot(const AppFileSnapshot &savedSnapshot) const
{
    // The file isn't read or its signer isn't known
    if (!m_file.isVerified()) {
        return savedSnapshot;
    }

    const bool isTaken = savedSnapshot.isEmpty() || isChangeAccepted(savedSnapshot);

    return isTaken ? m_file : savedSnapshot;
}

void FileChangeField::initialize(bool accept)
{
    m_cbAccept->setChecked(accept);
}

void FileChangeField::setAppInfo(const AppInfo &appInfo, const AppFileSnapshot &snapshot)
{
    m_snapshot = snapshot;
    m_file = appInfo.fileSnapshot();

    m_isFileChanged = isFileChanged();

    retranslateLabelChange();

    m_cbAccept->setVisible(m_isFileChanged);

    this->setVisible(m_isFileChanged || !m_snapshot.updateTime.isNull());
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

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_labelChange, m_cbAccept, /*stretch*/ nullptr }, /*margin=*/0);

    this->setLayout(layout);

    // Shown by the file's change
    this->setVisible(false);
}

void FileChangeField::retranslateLabelChange()
{
    m_labelChange->setText(m_isFileChanged ? fileChangeText() : snapshotUpdateText());
}

QString FileChangeField::fileChangeText() const
{
    QStringList details;

    if (m_file.version != m_snapshot.version) {
        details.append(QString("%1 → %2").arg(
                versionText(m_snapshot.version), versionText(m_file.version)));
    }

    if (!m_file.isSamePublisher(m_snapshot)) {
        details.append(m_file.signer.isEmpty() ? tr("not signed") : tr("publisher changed"));
    }

    return details.isEmpty() ? tr("File changed") : tr("File changed: %1").arg(details.join(", "));
}

// The same publisher's update taken by the Service
QString FileChangeField::snapshotUpdateText() const
{
    if (m_snapshot.updateTime.isNull())
        return {};

    return tr("Updated: %1 → %2, %3")
            .arg(versionText(m_snapshot.prevVersion), versionText(m_snapshot.version),
                    DateUtil::localeDateTime(m_snapshot.updateTime));
}

// The same file keeps its snapshot's acceptance
bool FileChangeField::isChangeAccepted(const AppFileSnapshot &savedSnapshot) const
{
    if (!m_cbAccept->isChecked() || m_file.hash == m_snapshot.hash)
        return false;

    return m_file.hash != savedSnapshot.hash;
}

bool FileChangeField::isFileChanged() const
{
    if (m_snapshot.isEmpty() || !m_file.isVerified())
        return false;

    const auto askMode = IniOptions::FileChangeAskMode(ini().fileChangeAskMode());

    return m_file.isChanged(m_snapshot, askMode);
}
