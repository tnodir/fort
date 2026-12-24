#ifndef CONNTRAFMANAGER_H
#define CONNTRAFMANAGER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <sqlite/sqlite_types.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqliteutilbase.h>

#include <util/classhelpers.h>
#include <util/expiringhash.h>
#include <util/ioc/iocservice.h>
#include <util/net/processipkey.h>
#include <util/net/tcpconn.h>
#include <util/triggertimer.h>

#include "conntrafflow.h"
#include "conntrafids.h"

class LogEntryFlowClosed;
class LogEntryFlowTraf;
class LogEntryStatTraf;

// The history of the allowed connections with their total traffic, and of their hosts' traffic by
// hours. The flows' traffic is summed in memory and written once a minute: the closed flows and the
// ones living longer
class ConnTrafManager : public QObject, public IocService, public SqliteUtilBase
{
    Q_OBJECT

public:
    explicit ConnTrafManager(const QString &filePath, QObject *parent = nullptr,
            quint32 openFlags = SqliteDb::OpenDefaultReadWrite);
    CLASS_DELETE_COPY_MOVE(ConnTrafManager)

    SqliteDb *sqliteDb() const override { return m_sqliteDb.data(); }

    void setUp() override;
    void tearDown() override;

    void logConn(const LogEntryConn &entry);
    void logFlowTraf(const LogEntryFlowTraf &entry, qint64 unixTime);
    void logFlowClosed(const LogEntryFlowClosed &entry, qint64 unixTime);
    void logStatTraf(const LogEntryStatTraf &entry);

    // The host name resolved after the flows' CONN
    void updateConnHost(const ProcessIpKey &key, const QString &name);

    // Delete the connections and the traffic, and shrink the file. An opened connection is
    // written anew with its further traffic only
    virtual bool clearHistory();
    virtual bool clearAppHistory(const QString &appPath);

    // Once a minute: writes the flows and deletes the rows over the limits
    void flush();

signals:
    void historyChanged();

protected:
    // Anew after a failed opening
    bool openDb();

    virtual bool readTcpConns(QSet<TcpConn> &conns) const;

    bool isFlushTimerActive() const { return m_flushTimer.isActive(); }

private:
    // A flow's row being written: the flow is changed after the commit only
    struct FlowWrite
    {
        qint64 connId = 0;
        ConnTrafFlow *flow = nullptr;
    };

    // A connection of the previous run's flow
    struct OpenConn
    {
        qint64 connId = 0; // the row's id, 0 - deleted by the history's clearing
        LogEntryConn conn; // its process, protocol, addresses and time only
    };

    void emitHistoryChanged();

    void setupByConfIni();
    void setupHistory();
    void setEnabled(bool enabled);
    void setFlushTimerActive(bool active);

    void setupDb();
    void restoreOpenConns();

    bool canLogConn(const LogEntryConn &entry) const;
    void closeReusedFlow(const LogEntryConn &entry);
    void waitConnHost(const LogEntryConn &entry);

    void addFlowTraf(quint64 flowId, const TrafBytes &bytes, qint64 unixTime);
    void continueOpenConn(ConnTrafFlow &flow);
    void closeOpenConn(const OpenConn &openConn, qint64 unixTime);
    void closeLostConns();
    void closeProcFlows(quint32 pid);
    void closeAllFlows();

    void updateTrafHour(qint64 unixTime);

    bool writeFlows(bool withYoung);
    QList<FlowWrite> takeFlowWrites(bool withYoung);
    void finishFlowWrites(const QList<FlowWrite> &writes);
    void limitClosedFlows();
    void removeClosedFlows();

    bool doWriteFlows(QList<FlowWrite> &writes);
    bool writeFlow(FlowWrite &write);
    bool writeConn(FlowWrite &write, qint64 appId, qint64 inheritAppId);
    bool insertConn(FlowWrite &write, qint64 appId, qint64 inheritAppId);
    bool writeHostTraf(const ConnTrafFlow &flow, qint64 appId);
    bool writeClosedConns();

    bool beginClear();
    bool endClear(bool ok);
    bool deleteAppRows(const QString &appPath, QList<quint64> &flowIds);

    void deleteOldRows();
    bool deleteOldConns(qint32 trafHour);
    bool deleteExcessConns();
    bool deleteOldTraf(qint32 trafHour);

    bool doneVars(const char *sql, const QVariantList &vars);

private:
    bool m_enabled = false;
    bool m_logLocalNet = false;
    bool m_openConnsAged = false; // the previous run's ones have outlived a flush

    qint32 m_trafHour = 0; // of the flows' traffic not written yet
    qint32 m_deletedHour = 0; // when the rows over the limits were deleted, 0 - to delete

    SqliteDbPtr m_sqliteDb;

    ConnTrafIds m_ids;

    QHash<quint64, ConnTrafFlow> m_flows; // flow_id => flow
    QList<ConnTrafFlow> m_replacedFlows; // closed, their ids are of other flows, not written yet

    QHash<quint64, OpenConn> m_openConns; // flow_id => connection, not logged again yet
    QHash<qint64, qint64> m_closedConns; // conn_id => end_time, 0 - unknown, not written yet

    ExpiringHash<ProcessIpKey, bool> m_hostWaits; // the flows logged without the process's name

    QTimer m_flushTimer;
    TriggerTimer m_changedTimer;
};

#endif // CONNTRAFMANAGER_H
