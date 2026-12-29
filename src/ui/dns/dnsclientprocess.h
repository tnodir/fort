#ifndef DNSCLIENTPROCESS_H
#define DNSCLIENTPROCESS_H

#include <QObject>

struct DnsClient;

// The process of the DNS forwarder's client by its socket: of a program sending the queries itself
// (e.g. nslookup), not by the DNS Client
class DnsClientProcess
{
public:
    // 0: not found, or the DNS Client (it asks for the other processes)
    static quint32 processId(const DnsClient &client);
};

#endif // DNSCLIENTPROCESS_H
