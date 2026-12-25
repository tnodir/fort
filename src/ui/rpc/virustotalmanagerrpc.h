#ifndef VIRUSTOTALMANAGERRPC_H
#define VIRUSTOTALMANAGERRPC_H

#include <QSet>

#include <control/control_types.h>
#include <virustotal/virustotalmanager.h>

class RpcManager;

class VirusTotalManagerRpc : public VirusTotalManager
{
    Q_OBJECT

public:
    explicit VirusTotalManagerRpc(QObject *parent = nullptr);

    void setUp() override;
    void tearDown() override { }

    void onCheckFinished(const QString &appPath, const VirusTotalReport &report);

    static QVariantList reportToVarList(const VirusTotalReport &report);
    static VirusTotalReport varListToReport(const QVariantList &v);

    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);

public slots:
    void checkFile(const QString &appPath, bool refresh = false) override;

private:
    void failCheck(
            const QString &appPath, VirusTotalReport::Status status, const QString &errorText = {});
    void failAllChecks();

private:
    QSet<QString> m_checkedPaths; // till the service's answer
};

#endif // VIRUSTOTALMANAGERRPC_H
