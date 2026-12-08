#ifndef APPCONNSEARCHMODEL_H
#define APPCONNSEARCHMODEL_H

#include "connsearchmodel.h"

class App;

class AppConnSearchModel : public ConnSearchModel
{
    Q_OBJECT

public:
    explicit AppConnSearchModel(QObject *parent = nullptr);

    const ConnApp &connApp() const { return m_app; }

    /* Returns whether the filter by the program is changed */
    bool setApp(const App &app);

    /* The program has an id or a path */
    static bool canFilterApp(const App &app);

protected:
    /* The program's connections only: by its id or path */
    bool isSearching() const override { return true; }
    const ConnApp *searchApp() const override { return &m_app; }

private:
    ConnApp m_app;
};

#endif // APPCONNSEARCHMODEL_H
