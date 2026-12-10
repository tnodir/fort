#ifndef FILECHANGEFIELD_H
#define FILECHANGEFIELD_H

#include <QWidget>

#include <conf/app.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QLabel)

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

    // Shown when the file differs from its snapshot, else when the snapshot was updated
    void setAppInfo(const AppInfo &appInfo, const AppFileSnapshot &snapshot);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void retranslateLabelChange();

    QString fileChangeText() const;
    QString snapshotUpdateText() const;

    bool isChangeAccepted(const AppFileSnapshot &savedSnapshot) const;
    bool isFileChanged() const;

private:
    bool m_isFileChanged = false;

    QLabel *m_labelChange = nullptr;
    QCheckBox *m_cbAccept = nullptr;

    AppFileSnapshot m_snapshot;
    AppFileSnapshot m_file;
};

#endif // FILECHANGEFIELD_H
