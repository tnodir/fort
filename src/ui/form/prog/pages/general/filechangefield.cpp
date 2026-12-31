#include "filechangefield.h"

#include <QCheckBox>
#include <QLabel>

#include <appinfo/appinfo.h>
#include <conf/confappmanager.h>
#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <util/dateutil.h>
#include <util/fileutil.h>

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
    if (!isFileAcceptable()) {
        return savedSnapshot;
    }

    // The mask's older file has no snapshot
    const bool isFirst = savedSnapshot.isEmpty() && !m_isFileChanged;

    return (isFirst || isChangeAccepted(savedSnapshot)) ? m_file : savedSnapshot;
}

void FileChangeField::initialize(bool accept)
{
    m_cbAccept->setChecked(accept);
}

void FileChangeField::setAppInfo(
        const App &app, const AppInfo &appInfo, const QString &maskFilePath)
{
    m_maskFilePath = maskFilePath;
    m_snapshot = app.fileSnapshot;
    m_file = appInfo.fileSnapshot();
    m_isFileMissing = !appInfo.fileExists;

    updateFileChange(app);

    retranslateLabelChange();

    m_cbAccept->setVisible(m_isFileChanged);

    this->setVisible(!m_labelChange->text().isEmpty());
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
    const QString text = labelText();
    const bool hasFileName = !text.isEmpty() && isMaskFile();

    m_labelChange->setText(
            hasFileName ? QString("%1: %2").arg(FileUtil::fileName(m_maskFilePath), text) : text);
    m_labelChange->setToolTip(labelToolTip());
}

QString FileChangeField::labelText() const
{
    if (m_isFileChanged)
        return fileChangeText();

    if (m_isAnotherPublisher) {
        return m_file.signer.isEmpty() ? tr("not signed") : tr("another publisher");
    }

    if (isMaskFile() && m_isFileMissing) {
        return tr("not found or not accessible");
    }

    if (isMaskFileUnverified()) {
        return tr("The file can't be verified");
    }

    return snapshotUpdateText();
}

QString FileChangeField::labelToolTip() const
{
    if (!(isMaskFile() && m_isFileChanged))
        return m_maskFilePath;

    return m_maskFilePath + "\n\n"
            + tr("The program's other changed files alert one by one.\n"
                 "To accept them all at once, check \"Accept all the files' changes\"\n"
                 "on the \"More\" tab.");
}

QString FileChangeField::fileChangeText() const
{
    const QStringList details = fileChangeDetails();

    return details.isEmpty() ? tr("File changed") : tr("File changed: %1").arg(details.join(", "));
}

QStringList FileChangeField::fileChangeDetails() const
{
    // The mask's file without its snapshot
    if (m_snapshot.isEmpty())
        return { versionText(m_file.version), tr("older version") };

    QStringList details;

    if (m_file.version != m_snapshot.version) {
        details.append(QString("%1 → %2").arg(
                versionText(m_snapshot.version), versionText(m_file.version)));
    }

    if (!m_file.isSamePublisher(m_snapshot)) {
        details.append(m_file.signer.isEmpty() ? tr("not signed") : tr("publisher changed"));
    }

    return details;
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

bool FileChangeField::isFileAcceptable() const
{
    // The file isn't read or its signer isn't known
    if (!m_file.isVerified())
        return false;

    // As the Service takes the mask's files: not another publisher's one
    return !isMaskFile() || m_hasSnapshotCheck;
}

// Its check is ended
bool FileChangeField::isMaskFileUnverified() const
{
    return isMaskFile() && m_file.signStatus != AppInfo::SignNone && !m_file.isVerified();
}

void FileChangeField::updateFileChange(const App &app)
{
    const auto askMode = IniOptions::FileChangeAskMode(ini().fileChangeAskMode());

    const bool isVerified = m_file.isVerified();

    m_isFileChanged =
            isVerified && confAppManager()->isAppFileChanged(app, m_maskFilePath, m_file, askMode);

    m_isAnotherPublisher = isVerified && isMaskFile() && app.publisherId != 0
            && confPublisherManager()->filePublisherId(m_file) != app.publisherId;

    m_hasSnapshotCheck = app.hasSnapshotCheck(askMode);
}
