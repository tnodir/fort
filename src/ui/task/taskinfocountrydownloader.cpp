#include "taskinfocountrydownloader.h"

#include <QDataStream>
#include <QLoggingCategory>

#include <conf/inioptions.h>
#include <fortglobal.h>
#include <fortsettings.h>

#include "taskmanager.h"

using namespace Fort;

namespace {

const QLoggingCategory LC("task.countryDownloader");

inline constexpr int TASK_INFO_VERSION = 1;

inline constexpr int DEFAULT_INTERVAL_MINUTES = 7 * 24 * 60;

QDataStream &operator<<(QDataStream &stream, const CountryDbInfo &info)
{
    return stream << info.url << info.month << info.eTag << info.lastModified << info.sourceModTime;
}

QDataStream &operator>>(QDataStream &stream, CountryDbInfo &info)
{
    return stream >> info.url >> info.month >> info.eTag >> info.lastModified >> info.sourceModTime;
}

QDataStream &operator<<(QDataStream &stream, const CountryDbError &error)
{
    return stream << qint8(error.code) << qint8(error.tableCode) << error.lineNo
                  << error.statusCode;
}

QDataStream &operator>>(QDataStream &stream, CountryDbError &error)
{
    qint8 code, tableCode;
    stream >> code >> tableCode >> error.lineNo >> error.statusCode;

    error.code = CountryDbError::ErrorCode(code);
    error.tableCode = CountryTableBuilder::ErrorCode(tableCode);

    return stream;
}

}

TaskInfoCountryDownloader::TaskInfoCountryDownloader(TaskManager &taskManager) :
    TaskInfo(CountryDownloader, taskManager)
{
    setEnabled(true);
    setIntervalMinutes(DEFAULT_INTERVAL_MINUTES);
}

QByteArray TaskInfoCountryDownloader::data() const
{
    QByteArray data;
    QDataStream stream(&data, QDataStream::WriteOnly);

    const quint16 infoVersion = TASK_INFO_VERSION;

    stream << infoVersion << m_error << m_info;

    return data;
}

void TaskInfoCountryDownloader::setData(const QByteArray &data)
{
    QDataStream stream(data);

    quint16 infoVersion = 0;
    stream >> infoVersion;

    if (infoVersion == 0 || infoVersion > TASK_INFO_VERSION)
        return;

    stream >> m_error >> m_info;
}

TaskCountryDownloader *TaskInfoCountryDownloader::countryDownloader() const
{
    return static_cast<TaskCountryDownloader *>(taskWorker());
}

bool TaskInfoCountryDownloader::processResult(bool success)
{
    const auto worker = countryDownloader();

    if (!success) {
        m_error = worker->error();

        qCDebug(LC) << "Failed:" << m_error.text();
        return false;
    }

    m_error = {};

    if (!worker->changed())
        return false;

    m_info = worker->info();

    emit taskManager()->countriesUpdated();

    return true;
}

void TaskInfoCountryDownloader::setupTaskWorker()
{
    TaskInfo::setupTaskWorker();

    auto worker = countryDownloader();

    worker->setUrl(ini().countryDbUrl());
    worker->setTableFilePath(settings()->countryTableFilePath());
    worker->setInfo(m_info);
}
