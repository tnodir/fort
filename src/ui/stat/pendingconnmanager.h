#ifndef PENDINGCONNMANAGER_H
#define PENDINGCONNMANAGER_H

#include <QTimer>
#include <QVector>

#include <functional>

#include <util/conf/connapp.h>

#include "statconnmanager.h"

class App;
class LogEntryPendingDecided;

class PendingConnManager : public StatConnManager
{
    Q_OBJECT

public:
    explicit PendingConnManager(
            const QString &filePath, QObject *parent = nullptr, quint32 openFlags = 0);
    CLASS_DELETE_COPY_MOVE(PendingConnManager)

    /* The user's decision of the pending connection */
    enum ConnDecision : qint8 {
        ConnBlock = 0,
        ConnAllow, // once, the outbound connection only
        ConnContinue, // by the current conf: blocked, when still asked
    };

    /* The decided connections are no longer pending: the others keep their ids, the Alert
     * Program window and the pending commands refer to them */
    bool isConnIdsContiguous() const override { return false; }

    bool logConn(const LogEntryConn &entry, bool urgent = false) override;

    /* The asked connection decided by the driver itself, e.g. by its process's checked file */
    void logPendingDecided(const LogEntryPendingDecided &entry);

    virtual bool decideConn(qint64 connId, ConnDecision decision);

    /* Returns the decided ones */
    QVector<qint64> decideConns(const QVector<qint64> &connIds, ConnDecision decision);

    /* Allow the pending connections' process for the seconds, 0 - till its exit */
    virtual bool allowProcess(quint32 processId, quint32 seconds);

    /* By the time of the App's last pending connection */
    using isConnAppSkippedCallback = bool(const ConnApp &app, qint64 lastConnTime);

    /* The oldest pending connection's App, except the skipped ones: null, when none */
    ConnApp oldestConnApp(const std::function<isConnAppSkippedCallback> &isSkipped) const;

    /* The program's not timed out pending connections, as AppPendingConnSearchModel lists them */
    int appConnsCount(const App &app) const;

    /* The connections logged till the time are timed out */
    static qint64 expireTime();

signals:
    void timedOutConnsDeleted(const QVector<quint64> &flowIds);

protected:
    void setupWorker() override;
    void setupConfManager() override;

    /* The pending connections are logged always: the Alert Program window shows them */
    bool canLogConn(const LogEntryConn & /*entry*/) const override { return true; }
    LogConnJob *createLogConnJob(const LogEntryConn &entry) const override;

    const char *migrationsSqlDir() const override;

    /* The pending connections don't survive the restart */
    bool isDbTemporary() const override { return true; }

    void checkClearConnOnStartup() override;

private:
    /* Reauthorize the not asked programs' pending connections by the driver's updated conf */
    void reauthApps(const QVector<qint64> &appIdList);
    void reauthAppConns(const App &app);

    void deleteProcessConns(quint32 processId);

    void deleteTimedOutConns();
    void blockTimedOutConns(const QVector<quint64> &flowIds);

private:
    qint64 m_lastConnTime = 0;

    QTimer m_timer;
};

#endif // PENDINGCONNMANAGER_H
