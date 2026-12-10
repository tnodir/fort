#ifndef LOGENTRYPROCSIGN_H
#define LOGENTRYPROCSIGN_H

#include "logentryprocpath.h"

class LogEntryProcSign : public LogEntryProcPath
{
public:
    using LogEntryProcPath::LogEntryProcPath;

    FortLogType type() const override { return FORT_LOG_TYPE_PROC_SIGN; }

    // The Program is found by the process's inherited name
    bool inherited() const { return m_inherited; }
    void setInherited(bool v) { m_inherited = v; }

    // The Program found by the path, which the file is checked for; 0 - none
    quint32 appId() const { return m_appId; }
    void setAppId(quint32 v) { m_appId = v; }

    qint64 createTime() const { return m_createTime; }
    void setCreateTime(qint64 v) { m_createTime = v; }

    bool writable() const { return m_writable; }
    void setWritable(bool v) { m_writable = v; }

    quint32 volumeSerial() const { return m_volumeSerial; }
    void setVolumeSerial(quint32 v) { m_volumeSerial = v; }

    quint64 fileId() const { return m_fileId; }
    void setFileId(quint64 v) { m_fileId = v; }

    qint64 usn() const { return m_usn; }
    void setUsn(qint64 v) { m_usn = v; }

private:
    bool m_inherited = false;
    bool m_writable = false;
    quint32 m_appId = 0;
    quint32 m_volumeSerial = 0;
    qint64 m_createTime = 0;
    quint64 m_fileId = 0;
    qint64 m_usn = 0;
};

#endif // LOGENTRYPROCSIGN_H
