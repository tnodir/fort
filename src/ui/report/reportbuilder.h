#ifndef REPORTBUILDER_H
#define REPORTBUILDER_H

#include <QMutex>
#include <QStringList>

#include <util/zipwriter.h>

QT_FORWARD_DECLARE_CLASS(QProcess)

class ProcessInfo;

// Cancels the report's creation from another thread: kills its running command
class ReportCancel final
{
public:
    bool isCancelled() const;
    void cancel();

    // The running command's process, nullptr after it: false when already cancelled
    bool setProcess(ProcessInfo *process);

private:
    bool m_cancelled = false;

    ProcessInfo *m_process = nullptr;

    mutable QMutex m_mutex;
};

// Writes the diagnostic files of a bug report into a ZIP archive.
// The suffix distinguishes the names of the files written by the service and by the UI client.
class ReportBuilder
{
public:
    explicit ReportBuilder(const QString &filePath, const QString &nameSuffix = {},
            ReportCancel *cancel = nullptr);

    bool create();
    bool openAppend();
    // Removes the archive on a failure or cancel
    bool close();

    void addLogs(const QString &logsPath, const QString &folderName);
    // The driver scripts' logs
    void addDriverLogs(const QString &logsPath);
    void addSystemInfo();
    void addDriverEvents();
    // The Service Control Manager's events of the driver's and Fort's services
    void addServiceEvents();
    void addWfpState();
    void addPermissions(const QStringList &paths);

private:
    void addFiles(
            const QString &dirPath, const QStringList &nameFilters, const QString &folderName);
    void addEvents(const QString &fileName, const QString &query);

    // A failure to write them fails the archive
    bool writeErrors();

    bool isCancelled() const;

    // Adds the command's output to the errors on its failure
    bool runCommand(QProcess &process, QByteArray *data = nullptr);
    QString runCommandSection(const QString &program, const QStringList &args);

    void addFile(const QString &name, const QByteArray &data, const QDateTime &modTime = {});
    void addFileByPath(const QString &name, const QString &filePath, const QDateTime &modTime = {});
    void addTextFile(const QString &name, const QString &text);

    void addError(const QString &message);

private:
    ReportCancel *m_cancel = nullptr;

    QString m_nameSuffix;
    QString m_errors;

    ZipWriter m_zip;
};

#endif // REPORTBUILDER_H
