#ifndef DNSMULTICASTRESOLVER_H
#define DNSMULTICASTRESOLVER_H

#include <QObject>

#include <memory>

#include "dnsanswer.h"
#include "dnsrequest.h"

struct DnsMulticastOwner;

// Resolves the local network's names by LLMNR and mDNS, not by the DNS servers (Windows 8+): the
// system doesn't fall back to them for the names its NRPT rule's servers fail
class DnsMulticastResolver : public QObject
{
    Q_OBJECT

public:
    explicit DnsMulticastResolver(QObject *parent = nullptr);
    ~DnsMulticastResolver() override;

    // Resolves the name instead of the A or AAAA query's one, the failed answer is given when the
    // name isn't found; false when it isn't queried
    bool resolve(const DnsRequest &request, const QString &name, const DnsAnswer &failedAnswer);

signals:
    void resolved(const DnsRequest &request, const DnsAnswer &answer);

private:
    // The pending queries are called back after the resolver's deletion
    std::shared_ptr<DnsMulticastOwner> m_owner;
};

#endif // DNSMULTICASTRESOLVER_H
