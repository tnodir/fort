#ifndef DNSSYSTEMQUERIESCHECK_H
#define DNSSYSTEMQUERIESCHECK_H

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <util/classhelpers.h>

class DnsQuery;
class QHostInfo;

// Whether the system resolver's queries reach the listener: its rule of the Name Resolution Policy
// Table may be overridden, e.g. by the Group Policy's ones, the adapters' DNS servers may be not
// set to it without the rule, or the connections to the listener may be blocked, e.g. by a VPN's
// DNS leak protection
class DnsSystemQueriesCheck : public QObject
{
    Q_OBJECT

public:
    explicit DnsSystemQueriesCheck(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(DnsSystemQueriesCheck)

    // Looking up or waiting for a retry
    bool isRunning() const { return isLookingUp() || m_retryTimer.isActive(); }

    // The last check was started within the time
    bool isStartedWithin(qint64 msecs) const
    {
        return m_startTimer.isValid() && !m_startTimer.hasExpired(msecs);
    }

    // Resolves a unique name by the system resolver; to retry: again a few times while it isn't
    // received
    void start(bool retry = false);
    void abort();

    // Whether the query is of the check's name, received by the listener
    bool checkQuery(const DnsQuery &query);

signals:
    // The listener's receipt of the query is processed before the lookup's end
    void finished(bool received);

private:
    bool isLookingUp() const { return m_lookupId >= 0; }

    void lookup();
    void endLookup();

    void onLookedUp(const QHostInfo &info);

private:
    bool m_received = false;

    quint8 m_retriesLeft = 0;

    int m_lookupId = -1;

    QElapsedTimer m_startTimer;
    QTimer m_retryTimer;

    QString m_name;
};

#endif // DNSSYSTEMQUERIESCHECK_H
