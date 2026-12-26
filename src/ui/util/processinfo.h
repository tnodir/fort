#ifndef PROCESSINFO_H
#define PROCESSINFO_H

#include <QObject>

using ProcessHandle = void *;

#define PROC_INVALID_PID    quint32(-1)
#define PROC_SYSTEM_PID     quint32(4)
#define PROC_INVALID_HANDLE nullptr

class ProcessInfo final
{
public:
    enum OpenFlag : quint8 {
        OpenInfo = 0x00,
        OpenTerminate = 0x01,
    };

    explicit ProcessInfo(quint32 pid = PROC_INVALID_PID, quint8 openFlags = OpenInfo);
    ~ProcessInfo();

    quint32 pid() const { return m_pid; }

    bool isValid() const { return m_pid != PROC_INVALID_PID && m_handle != PROC_INVALID_HANDLE; }

    QString path(bool isKernelPath = false) const;

    // FILETIME, 0 when unknown
    qint64 createTime() const;

    // Runs by the user of this process
    bool isCurrentUser() const;

    // Windows 8.1+, empty on Windows 7
    QString commandLine() const;

    bool terminateProcess(int exitCode);

    static quint32 currentPid();

private:
    void openProcess();
    void closeProcess();

private:
    quint8 m_openFlags = 0;
    quint32 m_pid = 0;
    ProcessHandle m_handle = PROC_INVALID_HANDLE;
};

#endif // PROCESSINFO_H
