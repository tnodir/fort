#include "appconnsearchmodel.h"

#include <conf/app.h>

AppConnSearchModel::AppConnSearchModel(QObject *parent) : ConnSearchModel(parent) { }

bool AppConnSearchModel::setApp(const App &app)
{
    const ConnApp connApp = app.connApp();

    if (m_app == connApp)
        return false;

    m_app = connApp;

    return true;
}

bool AppConnSearchModel::canFilterApp(const App &app)
{
    return !app.connApp().isNull();
}
