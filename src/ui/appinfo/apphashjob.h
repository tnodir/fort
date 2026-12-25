#ifndef APPHASHJOB_H
#define APPHASHJOB_H

#include "appbasejob.h"
#include "appinfo.h"

class AppInfoManager;

class AppHashJob : public AppBaseJob
{
public:
    using AppBaseJob::AppBaseJob;

    void doJob(WorkerManager *manager) override;
    void reportResult(WorkerManager *manager) override;

private:
    void loadContentHash(AppInfoManager *manager);
    void emitFinished(AppInfoManager *manager);

private:
    bool m_infoChanged = false;

    AppInfo m_appInfo;
};

#endif // APPHASHJOB_H
