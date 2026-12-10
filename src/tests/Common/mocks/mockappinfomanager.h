#ifndef MOCKAPPINFOMANAGER_H
#define MOCKAPPINFOMANAGER_H

#include <googletest.h>

#include <appinfo/appinfomanager.h>

class MockAppInfoManager : public AppInfoManager
{
    Q_OBJECT

public:
    explicit MockAppInfoManager(QObject *parent = nullptr);

    MOCK_METHOD(bool, loadFreshInfoFromDb, (const QString &appPath, AppInfo &appInfo), (override));

    MOCK_METHOD(void, lookupAppInfo, (const QString &appPath, bool withSign), (override));
    MOCK_METHOD(void, lookupAppInfoUrgent, (const QString &appPath), (override));
};

#endif // MOCKAPPINFOMANAGER_H
