#ifndef DNSCLIENTMANAGER_H
#define DNSCLIENTMANAGER_H

#include <QDeadlineTimer>
#include <QObject>
#include <QTimer>

#include <dns/dnsetwlistener.h>
#include <dns/dnshostsfile.h>
#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/net/processipkey.h>

// The host names of the processes' addresses by the DNS Client's answers to their queries (the
// cached ones too), for the connections' log: an address keeps its name for a fixed time after the
// last answer, as the answers' events have no TTL. Also the names of the addresses by the service's
// DNS forwarder's answers (to the Dnscache: of any process), by their TTL: they come before the
// connections, while the DNS Client's events usually come after them. Likewise the names of the
// live flows of the service's previous run, for their connections logged again after the restart.
// The names are kept in a file over the restart, for the programs' addresses cached before it. The
// listener's session stopped by another process is reopened
class DnsClientManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit DnsClientManager(const QString &hostsFilePath, QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(DnsClientManager)

    // Also of the DNS forwarder's queries' processes
    DnsEtwListener *listener() { return &m_listener; }

    void setUp() override;
    void tearDown() override;

    struct ConnHostName
    {
        bool ofProcess = false; // by the DNS Client's answer to the process
        QString name;
    };

    // By the DNS Client's answer to the process, else by the DNS forwarder's answer
    ConnHostName connHostName(const ProcessIpKey &key) const;

    void addForwarderAnswer(
            const QString &name, const DnsAddresses &addresses, qint64 lifetimeMsecs);

    // The name of a live flow of the service's previous run, for its connection logged again:
    // kept as the answer's one
    void addFlowHost(const ProcessIpKey &key, const QString &name);

signals:
    // The address had no or another name: its connections logged before the answer have none or
    // the DNS forwarder's one
    void hostNameAdded(const ProcessIpKey &key, const QString &name);

private:
    bool hasHostsFile() const { return !m_hostsFilePath.isEmpty(); }

    bool openListener();
    void reopenListener();
    void checkListener();

    void saveHosts();

    void addAnswer(const DnsClientAnswer &answer);
    void addHosts(quint32 pid, const DnsAddresses &addresses, const QString &name,
            const QDeadlineTimer &deadline);
    void addHost(const ProcessIpKey &key, const QString &name, const QDeadlineTimer &deadline);

private:
    QString m_hostsFilePath;

    DnsHostsHash m_hosts; // the DNS forwarder's ones by the process id 0

    QDeadlineTimer m_listenerReopenDeadline; // since the last open

    QTimer m_reopenTimer;

    DnsEtwListener m_listener;
};

#endif // DNSCLIENTMANAGER_H
