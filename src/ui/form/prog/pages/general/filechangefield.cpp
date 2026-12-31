#include "filechangefield.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>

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

    retranslateLineChange();

    m_cbAccept->setVisible(m_isFileChanged);
    m_iconAlert->setVisible(!alertText().isEmpty());

    this->setVisible(!m_lineChange->text().isEmpty());
}

void FileChangeField::retranslateUi()
{
    //: Accept the file's change
    m_cbAccept->setText(tr("Accept"));
    m_cbAccept->setToolTip(tr("Save the changed file as the program's one:\n"
                              "without it the program alerts again"));

    retranslateLineChange();
}

void FileChangeField::setupUi()
{
    m_cbAccept = ControlUtil::createCheckBox();
    m_cbAccept->setObjectName("cbAccept");

    m_iconAlert = ControlUtil::createIconLabel(":/icons/error.png", QSize(16, 16));
    m_iconAlert->setObjectName("iconAlert");

    // A long text is clipped: doesn't widen the window
    m_lineChange = ControlUtil::createLineLabel();
    m_lineChange->setObjectName("lineChange");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_cbAccept, m_iconAlert, m_lineChange }, /*margin=*/0);
    layout->setSpacing(6);

    this->setLayout(layout);

    // Shown by the file's change
    this->setVisible(false);
}

void FileChangeField::retranslateLineChange()
{
    const QString text = lineText();
    const bool hasFileName = !text.isEmpty() && isMaskFile();

    ControlUtil::updateLineText(m_lineChange,
            hasFileName ? QString("%1: %2").arg(FileUtil::fileName(m_maskFilePath), text) : text);
    m_lineChange->setToolTip(lineToolTip(text));
}

QString FileChangeField::lineText() const
{
    const QString text = alertText();

    return !text.isEmpty() ? text : snapshotUpdateText();
}

QString FileChangeField::alertText() const
{
    if (m_isFileChanged)
        return fileChangeText();

    if (m_isAnotherPublisher) {
        return otherPublisherText(tr("another publisher"));
    }

    if (isMaskFile() && m_isFileMissing) {
        return tr("not found or not accessible");
    }

    if (isMaskFileUnverified()) {
        return tr("can't be verified");
    }

    return {};
}

// The line's end may be clipped
QString FileChangeField::lineToolTip(const QString &text) const
{
    if (!isMaskFile())
        return text;

    const QString toolTip = m_maskFilePath + '\n' + text;

    if (!m_isFileChanged)
        return toolTip;

    return toolTip + "\n\n"
            + tr("The program's other changed files alert one by one.\n"
                 "To accept them all at once, check \"Accept all the files' changes\"\n"
                 "on the \"More\" tab.");
}

QString FileChangeField::fileChangeText() const
{
    // The mask's file without its snapshot
    if (m_snapshot.isEmpty()) {
        return QString("%1, %2").arg(versionText(m_file.version), tr("older version"));
    }

    QStringList details = { versionChangeText(), changeReasonText() };
    details.removeAll(QString());

    return details.join(", ");
}

QString FileChangeField::versionChangeText() const
{
    if (m_file.version == m_snapshot.version) {
        return m_file.version;
    }

    return QString("%1 → %2").arg(versionText(m_snapshot.version), versionText(m_file.version));
}

QString FileChangeField::changeReasonText() const
{
    if (!m_file.isSamePublisher(m_snapshot)) {
        return otherPublisherText(tr("publisher changed"));
    }

    // Else the changed version tells it
    return (m_file.version == m_snapshot.version) ? tr("other content") : QString();
}

QString FileChangeField::otherPublisherText(const QString &signedText) const
{
    return m_file.signer.isEmpty() ? tr("not signed") : signedText;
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
