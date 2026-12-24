#ifndef CONNTRAFFLOW_H
#define CONNTRAFFLOW_H

#include <log/logentryconn.h>

#include "trafbytes.h"

// An allowed connection's flow, its traffic is written to the history
struct ConnTrafFlow
{
    // The paths are taken at once: the process may exit and its drive be removed till the write
    void setConn(const LogEntryConn &entry)
    {
        conn = entry;
        path = entry.path();
        inheritPath = entry.inheritPath();
    }

    // The short flows are written once, on their closing
    bool isWritable(bool withYoung) const { return (closed || aged || withYoung) && isEdited(); }

    bool isEdited() const { return !bytes.isEmpty() || (!cleared && (closed || edited)); }

    // The row is deleted by the history's clearing: a new one is for the further traffic only
    void clear()
    {
        cleared = true;
        connId = 0;
    }

    void addTraf(const TrafBytes &trafBytes, qint64 unixTime)
    {
        bytes += trafBytes;
        endTime = unixTime;
    }

    bool closed = false;
    bool aged = false; // it has outlived a flush
    bool cleared = false; // no traffic since the history's clearing
    bool edited = false; // the connection's data are changed since its row's write

    qint64 connId = 0; // the row's id, 0 - not written yet
    qint64 endTime = 0; // of the last traffic

    TrafBytes bytes; // not written yet

    QString path; // of the program
    QString inheritPath;

    LogEntryConn conn;
};

#endif // CONNTRAFFLOW_H
