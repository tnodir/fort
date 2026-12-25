#ifndef RPCMANAGER_H
#define RPCMANAGER_H

#include <QObject>
#include <QVariant>

#include <control/control.h>
#include <control/controlworker.h>
#include <util/ioc/iocservice.h>

struct ProcessCommandArgs;

class RpcManager : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit RpcManager(QObject *parent = nullptr);

    Control::Command resultCommand() const { return m_resultCommand; }
    QVariantList resultArgs() const { return m_resultArgs; }

    // The last call's request is sent, but its result isn't got in time: the service may be busy
    bool isResultTimedOut() const { return m_isResultTimedOut; }

    QString errorMessage() const { return m_errorMessage; }

    ControlWorker *client() const { return m_client; }

    void setUp() override;
    void tearDown() override;

    bool waitResult(int msecs = ControlWorker::defaultWaitMsecs);
    void sendResult(ControlWorker *w, quint32 requestId, bool ok, const QVariantList &args = {});

    bool invokeOnServer(Control::Command cmd, const QVariantList &args = {});
    bool doOnServer(Control::Command cmd, const QVariantList &args = {},
            QVariantList *resArgs = nullptr, int waitMsecs = ControlWorker::defaultWaitMsecs);
    // Unlike doOnServer(), leaves the errorMessage() to the caller
    bool callOnServer(Control::Command cmd, const QVariantList &args = {},
            QVariantList *resArgs = nullptr, int waitMsecs = ControlWorker::defaultWaitMsecs);

    void invokeOnClients(Control::Command cmd, const QVariantList &args = {});

    bool processCommandRpc(const ProcessCommandArgs &p, ProcessCommandResult &r);

    template<typename F>
    constexpr static F *getProcessFunc(Control::Command command, F *const funcList[], int minIndex,
            int maxIndex, F *defaultFunc = nullptr)
    {
        if (command < minIndex || command > maxIndex)
            return defaultFunc;

        const int funcIndex = command - minIndex;
        return funcList[funcIndex];
    }

private:
    void setupServerSignals();

    void setupClient();
    void closeClient();

    bool sendToServer(Control::Command cmd, const QVariantList &args);
    bool checkErrorBox(bool ok) const;

    bool checkClientValidated(ControlWorker *w) const;
    void initClientOnServer(ControlWorker *w) const;

    bool processManagerRpc(const ProcessCommandArgs &p, ProcessCommandResult &r);

private:
    bool m_isResultTimedOut = false;

    Control::Command m_resultCommand = Control::CommandNone;
    quint32 m_resultRequestId = 0;
    QVariantList m_resultArgs;

    QString m_errorMessage;

    ControlWorker *m_client = nullptr;
};

#endif // RPCMANAGER_H
