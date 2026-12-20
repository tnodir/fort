#ifndef CONFAPPSWALKER_H
#define CONFAPPSWALKER_H

#include <QObject>

#include <functional>

class App;

using walkAppsCallback = bool(App &app);
using walkTrustedPublishersCallback = bool(quint16 publisherId);

class ConfAppsWalker
{
public:
    virtual bool walkApps(const std::function<walkAppsCallback> &func) const = 0;

    // The enabled trusted publishers
    virtual bool walkTrustedPublishers(
            const std::function<walkTrustedPublishersCallback> &func) const = 0;
};

#endif // CONFAPPSWALKER_H
