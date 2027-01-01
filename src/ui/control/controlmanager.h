#ifndef CONTROLMANAGER_H
#define CONTROLMANAGER_H

#include <QObject>
#include <QVariant>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "control.h"
#include "controlworker.h"

QT_FORWARD_DECLARE_CLASS(QLocalServer)
QT_FORWARD_DECLARE_CLASS(QTimer)

class ControlManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit ControlManager(QObject *parent = nullptr);
    ~ControlManager() override;
    CLASS_DELETE_COPY_MOVE(ControlManager)

    const QList<ControlWorker *> &clients() const { return m_clients; }

    void setUp() override;

    virtual ControlWorker *newServiceClient(QObject *parent = nullptr) const;

    // Retries by the timer till close()
    bool listen();
    void close();

    void closeAllClients();

    bool processCommandClient(ProcessCommandResult &r);

    bool postCommand(Control::Command command, const QVariantList &args,
            ProcessCommandResult *r = nullptr,
            int resultWaitMsecs = ControlWorker::defaultWaitMsecs);

private slots:
    bool connectToAnyServer(ControlWorker &w);

    void onNewConnection();
    void onDisconnected();

    bool processRequest(Control::Command command, quint32 requestId, const QVariantList &args);

private:
    bool openServer(QString &errorString);

    void startListenTimer(const QString &errorString);
    void stopListenTimer();

    bool runCommandLine(ProcessCommandResult &r);

    bool readPassword(ProcessCommandResult &r);
    bool postPassword(ControlWorker &w, Control::Command &resultCommand, ProcessCommandResult *r);

    static QString getServerName(bool isService = false);

private:
    QLocalServer *m_server = nullptr;
    QTimer *m_listenTimer = nullptr;

    QString m_password; // of the control client's command

    QList<ControlWorker *> m_clients;
};

#endif // CONTROLMANAGER_H
