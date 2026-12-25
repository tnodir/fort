#include "taskinfoupdatechecker.h"

#include <QDataStream>
#include <QLoggingCategory>
#include <QVersionNumber>

#include <fort_version.h>

#include "taskmanager.h"
#include "taskupdatechecker.h"

namespace {

const QLoggingCategory LC("task.updateChecker");

inline constexpr int TASK_INFO_VERSION = 4;

}

TaskInfoUpdateChecker::TaskInfoUpdateChecker(TaskManager &taskManager) :
    TaskInfo(UpdateChecker, taskManager)
{
}

bool TaskInfoUpdateChecker::isNewVersion() const
{
    if (version().isEmpty())
        return false;

    if (version() == QLatin1String(APP_VERSION_STR) + APP_VERSION_BUILD_STR)
        return false;

    return QVersionNumber::fromString(version())
            >= QVersionNumber(APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);
}

QByteArray TaskInfoUpdateChecker::data() const
{
    QByteArray data;
    QDataStream stream(&data, QDataStream::WriteOnly);

    // Store data
    const quint16 infoVersion = TASK_INFO_VERSION;

    stream << infoVersion << QString::fromLatin1(APP_VERSION_STR) << m_version << m_releaseText
           << m_installer.url << m_installer.size << m_installer.checksum << m_errorText;

    return data;
}

void TaskInfoUpdateChecker::setData(const QByteArray &data)
{
    QDataStream stream(data);

    // Check version
    quint16 infoVersion;
    stream >> infoVersion;

    if (infoVersion > TASK_INFO_VERSION)
        return;

    // COMPAT: v3.22.6: Checksum
    if (infoVersion < 4)
        return;

    // Load data
    QString appVersion;

    stream >> appVersion;

    if (appVersion != APP_VERSION_STR)
        return; // app upgraded

    stream >> m_version >> m_releaseText >> m_installer.url >> m_installer.size
            >> m_installer.checksum >> m_errorText;

    emitAppVersionUpdated();
}

TaskUpdateChecker *TaskInfoUpdateChecker::updateChecker() const
{
    return static_cast<TaskUpdateChecker *>(taskWorker());
}

bool TaskInfoUpdateChecker::processResult(bool success)
{
    const auto worker = updateChecker();

    m_errorText = worker->errorText();

    if (!success) {
        qCDebug(LC) << "Failed:" << m_errorText;
        return false;
    }

    const bool isSameVersion = (m_version == worker->version());

    if (isSameVersion && m_installer == worker->installer()) {
        qCDebug(LC) << "Same version";
        return false;
    }

    m_version = worker->version();
    m_releaseText = worker->releaseText();
    m_installer = worker->installer();

    emitAppVersionUpdated();

    if (isSameVersion) {
        qCDebug(LC) << "Installer changed:" << m_version;
    } else if (isNewVersion()) {
        qCDebug(LC) << "New version found:" << m_version;

        emit taskManager()->appVersionDownloaded(m_version);
    } else {
        qCDebug(LC) << "Old version found:" << m_version;
    }

    return true;
}

void TaskInfoUpdateChecker::emitAppVersionUpdated()
{
    emit taskManager()->appVersionUpdated();
}
