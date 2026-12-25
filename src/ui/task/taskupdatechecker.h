#ifndef TASKUPDATECHECKER_H
#define TASKUPDATECHECKER_H

#include "taskdownloader.h"
#include "updateinstaller.h"

class TaskUpdateChecker : public TaskDownloader
{
    Q_OBJECT

public:
    explicit TaskUpdateChecker(QObject *parent = nullptr);

    QString version() const { return m_version; }
    const UpdateInstaller &installer() const { return m_installer; }

    QString releaseText() const;

    QString errorText() const { return m_errorText; }

protected:
    bool setupDownloader() override;

protected slots:
    void downloadFinished(const QByteArray &data, bool success) override;

private:
    bool parseBuffer(const QByteArray &buffer);

private:
    QString m_version;

    QString m_releaseName;
    QString m_publishedAt;
    QString m_releaseNotes;

    UpdateInstaller m_installer;

    QString m_errorText;
};

#endif // TASKUPDATECHECKER_H
