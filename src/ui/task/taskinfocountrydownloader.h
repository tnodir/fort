#ifndef TASKINFOCOUNTRYDOWNLOADER_H
#define TASKINFOCOUNTRYDOWNLOADER_H

#include "taskcountrydownloader.h"
#include "taskinfo.h"

class TaskInfoCountryDownloader : public TaskInfo
{
    Q_OBJECT

public:
    explicit TaskInfoCountryDownloader(TaskManager &taskManager);

    const CountryDbInfo &info() const { return m_info; }

    QByteArray data() const override;
    void setData(const QByteArray &data) override;

    QString lastErrorText() const override { return m_error.text(); }

    TaskCountryDownloader *countryDownloader() const;

public slots:
    bool processResult(bool success) override;

protected slots:
    void setupTaskWorker() override;

private:
    CountryDbError m_error;

    CountryDbInfo m_info;
};

#endif // TASKINFOCOUNTRYDOWNLOADER_H
