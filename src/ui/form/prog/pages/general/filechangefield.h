#ifndef FILECHANGEFIELD_H
#define FILECHANGEFIELD_H

#include <QWidget>

#include <conf/app.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLineEdit)

class AppInfo;

class FileChangeField : public QWidget
{
    Q_OBJECT

public:
    explicit FileChangeField(QWidget *parent = nullptr);

    QCheckBox *cbAccept() const { return m_cbAccept; }

    // The snapshot to save: the file's one, if the change is accepted or none was taken, else the
    // saved one: it may be updated by the Service since it was shown
    AppFileSnapshot fileSnapshot(const AppFileSnapshot &savedSnapshot) const;

    void initialize(bool accept);

    // Shown when the file differs from the Program's snapshot, else when the snapshot was updated.
    // The mask's file is the alerted one, its path is shown too: in its actual case, if it's known.
    void setAppInfo(const App &app, const AppInfo &appInfo, const QString &maskFilePath = {});

public slots:
    void retranslateUi();

private:
    void setupUi();

    void retranslateLineChange();

    QString lineText() const;
    QString alertText() const;
    QString lineToolTip(const QString &text) const;
    QString fileChangeText() const;
    QString versionChangeText() const;
    QString changeReasonText() const;
    QString otherPublisherText(const QString &signedText) const;
    QString snapshotUpdateText() const;

    bool isChangeAccepted(const AppFileSnapshot &savedSnapshot) const;
    bool isFileAcceptable() const;
    bool isMaskFile() const { return !m_maskFilePath.isEmpty(); }
    bool isMaskFileUnverified() const;

    void updateFileChange(const App &app);

private:
    bool m_isFileChanged = false;
    bool m_isAnotherPublisher = false; // than the mask's one
    bool m_hasSnapshotCheck = false;
    bool m_isFileMissing = false;

    QCheckBox *m_cbAccept = nullptr;
    QLabel *m_iconAlert = nullptr;
    QLineEdit *m_lineChange = nullptr;

    QString m_maskFilePath;

    AppFileSnapshot m_snapshot;
    AppFileSnapshot m_file;
};

#endif // FILECHANGEFIELD_H
