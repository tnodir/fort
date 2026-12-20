#include "mockappinfomanager.h"

MockAppInfoManager::MockAppInfoManager(QObject *parent) : AppInfoManager(":memory:", parent)
{
    ON_CALL(*this, lookupAppInfo).WillByDefault(Return(true));
}
