#ifndef APPINFOMANAGERRPC_H
#define APPINFOMANAGERRPC_H

#include <appinfo/appinfomanager.h>
#include <control/control_types.h>

class RpcManager;

class AppInfoManagerRpc : public AppInfoManager
{
    Q_OBJECT

public:
    explicit AppInfoManagerRpc(const QString &filePath, bool noCache, QObject *parent = nullptr);

    void setUp() override;

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
    static void setupClientSignals(RpcManager *rpcManager);

public slots:
    bool lookupAppInfo(const QString &appPath, bool withSign) override;
    bool lookupContentHash(const QString &appPath, QString *errorText = nullptr) override;

private:
    bool isSignLookupRefused() const;

private:
    bool m_isSignLookupFailed = false;
};

#endif // APPINFOMANAGERRPC_H
