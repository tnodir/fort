#ifndef APPINFOJOB_H
#define APPINFOJOB_H

#include "appbasejob.h"
#include "appinfo.h"

class AppInfoManager;

class AppInfoJob : public AppBaseJob
{
public:
    explicit AppInfoJob(const QString &appPath, bool urgent = false);

    void doJob(WorkerManager *manager) override;
    void reportResult(WorkerManager *manager) override;

private:
    void emitFinished(AppInfoManager *manager);

private:
    bool m_urgent = false;

    AppInfo m_appInfo;
};

#endif // APPINFOJOB_H
