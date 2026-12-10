#ifndef APPINFOJOB_H
#define APPINFOJOB_H

#include "appbasejob.h"
#include "appinfo.h"

class AppInfoManager;

class AppInfoJob : public AppBaseJob
{
public:
    explicit AppInfoJob(
            AppInfoManager *manager, const QString &appPath, bool withSign, bool urgent = false);

    void doJob(WorkerManager *manager) override;
    void reportResult(WorkerManager *manager) override;

private:
    bool m_withSign = false;
    bool m_urgent = false;
    bool m_infoChanged = false;

    AppInfoManager *m_manager = nullptr;

    AppInfo m_appInfo;
};

#endif // APPINFOJOB_H
