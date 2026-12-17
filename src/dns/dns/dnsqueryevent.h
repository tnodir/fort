#ifndef DNSQUERYEVENT_H
#define DNSQUERYEVENT_H

#include <QString>

// The DNS Client's ETW event of a query: a process started it (3006, written by the process), or
// the DNS Client sent it to a server (3010, written before the sending)
struct DnsQueryEvent
{
    bool isSent = false; // 3010, else 3006

    quint16 type = 0;

    // 3006: the process; 3010: its ClientPID, 0 when the event has none (Windows 10)
    quint32 pid = 0;

    qint64 timeUs = 0; // the event's timestamp, of DnsEtwListener::currentTimeUs()

    QString name;
};

#endif // DNSQUERYEVENT_H
