#include "reportbuilder.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryFile>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <fort_version.h>

#include <util/fileutil.h>
#include <util/processinfo.h>
#include <util/startuputil.h>

namespace {

inline constexpr int CommandTimeoutMsecs = 60 * 1000;

struct CommandOutput
{
    int exitCode = -1;
    QString commandLine;
    QString error;
    QByteArray data;
    QByteArray errorData;
};

// The console programs write to a pipe in the OEM code page
QString fromOemCodePage(const QByteArray &data)
{
    const int dataSize = int(data.size());

    const int size = MultiByteToWideChar(CP_OEMCP, 0, data.constData(), dataSize, nullptr, 0);

    QString text(size, Qt::Uninitialized);
    MultiByteToWideChar(CP_OEMCP, 0, data.constData(), dataSize,
            reinterpret_cast<wchar_t *>(text.data()), size);

    return text;
}

QString processCommandLine(const QProcess &process)
{
    const QString nativeArgs = process.nativeArguments();

    return process.program() + ' '
            + (nativeArgs.isEmpty() ? process.arguments().join(' ') : nativeArgs);
}

// Kills the process on a timeout or cancel
int waitProcess(QProcess &process, ReportCancel *cancel)
{
    ProcessInfo processInfo(quint32(process.processId()), ProcessInfo::OpenTerminate);

    const bool cancelled = cancel && !cancel->setProcess(&processInfo);
    const bool finished = !cancelled && process.waitForFinished(CommandTimeoutMsecs);

    if (cancel) {
        cancel->setProcess(nullptr);
    }

    if (finished) {
        return process.exitCode();
    }

    process.kill();
    process.waitForFinished();

    return -1;
}

CommandOutput runProcess(QProcess &process, ReportCancel *cancel)
{
    CommandOutput out = { .commandLine = processCommandLine(process) };

    process.start();

    if (!process.waitForStarted()) {
        out.error = process.errorString();
        return out;
    }

    out.exitCode = waitProcess(process, cancel);
    out.data = process.readAllStandardOutput();
    out.errorData = process.readAllStandardError();

    return out;
}

QString commandSection(const CommandOutput &out)
{
    const QString result = out.error.isEmpty()
            ? "[Exit code: " + QString::number(out.exitCode) + ']'
            : "[Error: " + out.error + ']';

    return "> " + out.commandLine + "\r\n" + fromOemCodePage(out.data)
            + fromOemCodePage(out.errorData) + result + "\r\n\r\n";
}

}

bool ReportCancel::isCancelled() const
{
    QMutexLocker locker(&m_mutex);

    return m_cancelled;
}

void ReportCancel::cancel()
{
    QMutexLocker locker(&m_mutex);

    m_cancelled = true;

    if (m_process) {
        m_process->terminateProcess(1);
    }
}

bool ReportCancel::setProcess(ProcessInfo *process)
{
    QMutexLocker locker(&m_mutex);

    m_process = process;

    return !m_cancelled;
}

ReportBuilder::ReportBuilder(
        const QString &filePath, const QString &nameSuffix, ReportCancel *cancel) :
    m_cancel(cancel), m_nameSuffix(nameSuffix), m_zip(filePath)
{
}

bool ReportBuilder::create()
{
    return m_zip.create();
}

bool ReportBuilder::openAppend()
{
    return m_zip.openAppend();
}

bool ReportBuilder::close()
{
    const bool ok = writeErrors() && m_zip.close();

    if (ok && !isCancelled())
        return true;

    m_zip.remove();
    return false;
}

void ReportBuilder::addLogs(const QString &logsPath, const QString &folderName)
{
    addFiles(logsPath, { "log_fort_*.txt", "crash_fort_*" }, folderName);
}

void ReportBuilder::addDriverLogs(const QString &logsPath)
{
    addFiles(logsPath, { "log_fort_driver*" }, "DriverLogs");
}

void ReportBuilder::addSystemInfo()
{
    QString text = APP_NAME " v" APP_VERSION_STR APP_VERSION_BUILD_STR "\r\n\r\n";

    text += runCommandSection("cmd.exe", { "/c", "ver" });

    for (const wchar_t *serviceName :
            { StartupUtil::driverServiceName(), StartupUtil::serviceName() }) {
        const QString name = QString::fromWCharArray(serviceName);

        text += runCommandSection("sc.exe", { "query", name });
        text += runCommandSection("sc.exe", { "qc", name });
    }

    addTextFile("system.txt", text);
}

void ReportBuilder::addDriverEvents()
{
    addEvents("fortfw-events.xml", "*[System[Provider[@Name='fortfw']]]");
}

void ReportBuilder::addServiceEvents()
{
    // Its events name a service by the name or by the display name
    QStringList dataConditions;
    for (const wchar_t *name :
            { StartupUtil::driverServiceName(), StartupUtil::driverServiceDisplayName(),
                    StartupUtil::serviceName(), StartupUtil::serviceDisplayName() }) {
        dataConditions.append("Data='" + QString::fromWCharArray(name) + "'");
    }

    addEvents("scm-events.xml",
            "*[System[Provider[@Name='Service Control Manager']] and EventData["
                    + dataConditions.join(" or ") + "]]");
}

void ReportBuilder::addWfpState()
{
    QString tempFilePath;

    // QTemporaryFile::close() keeps its handle open till the destructor: netsh can't rewrite it
    {
        QTemporaryFile tempFile(QDir::tempPath() + "/fort-wfpstate-XXXXXX.xml");
        tempFile.setAutoRemove(false);

        if (!tempFile.open()) {
            addError("Cannot create a temporary file: " + tempFile.errorString());
            return;
        }

        tempFilePath = tempFile.fileName();
    }

    QProcess process;
    process.setProgram("netsh.exe");
    process.setNativeArguments(
            "wfp show state file=\"" + QDir::toNativeSeparators(tempFilePath) + '"');

    if (runCommand(process)) {
        addFileByPath("wfpstate.xml", tempFilePath);
    }

    FileUtil::removeFile(tempFilePath);
}

void ReportBuilder::addPermissions(const QStringList &paths)
{
    QStringList nativePaths;

    for (const QString &path : paths) {
        const QString nativePath = QDir::toNativeSeparators(QDir::cleanPath(path));

        if (!nativePaths.contains(nativePath, Qt::CaseInsensitive)) {
            nativePaths.append(nativePath);
        }
    }

    QString text;

    for (const QString &nativePath : std::as_const(nativePaths)) {
        text += runCommandSection("icacls.exe", { nativePath });
    }

    addTextFile("permissions" + m_nameSuffix + ".txt", text);
}

void ReportBuilder::addFiles(
        const QString &dirPath, const QStringList &nameFilters, const QString &folderName)
{
    const QDir dir(dirPath);

    const QFileInfoList fileInfos = dir.entryInfoList(nameFilters, QDir::Files, QDir::Name);

    for (const QFileInfo &fi : fileInfos) {
        addFileByPath(folderName + '/' + fi.fileName(), fi.filePath(), FileUtil::fileModTime(fi));
    }
}

void ReportBuilder::addEvents(const QString &fileName, const QString &query)
{
    QProcess process;
    process.setProgram("wevtutil.exe");
    process.setArguments(
            { "qe", "System", "/q:" + query, "/f:RenderedXml", "/e:Events", "/rd:true", "/c:100" });

    QByteArray data;
    if (!runCommand(process, &data))
        return;

    // It writes to a pipe in the ANSI code page, without the XML's encoding declaration
    addFile(fileName, QString::fromLocal8Bit(data).toUtf8());
}

bool ReportBuilder::writeErrors()
{
    return m_errors.isEmpty()
            || m_zip.addFile("errors" + m_nameSuffix + ".txt", m_errors.toUtf8(), {});
}

bool ReportBuilder::isCancelled() const
{
    return m_cancel && m_cancel->isCancelled();
}

bool ReportBuilder::runCommand(QProcess &process, QByteArray *data)
{
    const CommandOutput out = runProcess(process, m_cancel);

    if (out.exitCode != 0) {
        addError(commandSection(out));
        return false;
    }

    if (data) {
        *data = out.data;
    }

    return true;
}

QString ReportBuilder::runCommandSection(const QString &program, const QStringList &args)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(args);

    return commandSection(runProcess(process, m_cancel));
}

void ReportBuilder::addFile(const QString &name, const QByteArray &data, const QDateTime &modTime)
{
    if (!m_zip.addFile(name, data, modTime)) {
        addError("Cannot add " + name);
    }
}

void ReportBuilder::addFileByPath(
        const QString &name, const QString &filePath, const QDateTime &modTime)
{
    QFile file(filePath);

    if (!file.open(QFile::ReadOnly)) {
        addError("Cannot read " + filePath + ": " + file.errorString());
        return;
    }

    addFile(name, file.readAll(), modTime);
}

void ReportBuilder::addTextFile(const QString &name, const QString &text)
{
    addFile(name, text.toUtf8());
}

void ReportBuilder::addError(const QString &message)
{
    m_errors += message + "\r\n";
}
