#ifndef TASKINFOUPDATECHECKER_H
#define TASKINFOUPDATECHECKER_H

#include "taskinfo.h"
#include "updateinstaller.h"

class TaskUpdateChecker;

class TaskInfoUpdateChecker : public TaskInfo
{
    Q_OBJECT

public:
    explicit TaskInfoUpdateChecker(TaskManager &taskManager);

    bool isNewVersion() const;
    QString version() const { return m_version; }
    QString releaseText() const { return m_releaseText; }
    const UpdateInstaller &installer() const { return m_installer; }

    QByteArray data() const override;
    void setData(const QByteArray &data) override;

    QString lastErrorText() const override { return m_errorText; }

    TaskUpdateChecker *updateChecker() const;

public slots:
    bool processResult(bool success) override;

private:
    void emitAppVersionUpdated();

private:
    QString m_version;
    QString m_releaseText;

    UpdateInstaller m_installer;

    QString m_errorText;
};

#endif // TASKINFOUPDATECHECKER_H
