#ifndef CONNLISTFILTER_H
#define CONNLISTFILTER_H

#include <QtGlobal>
#include <qnamespace.h>

#include "connapp.h"

class Conn;

// The connections' filter by their flags: a flag is either ignored or matched with its value;
// and by their program
class ConnListFilter
{
public:
    enum FilterFlag : quint8 {
        FilterNone = 0,
        FilterBlocked = (1 << 0),
        FilterInbound = (1 << 1),
        FilterAlerted = (1 << 2),
        FilterTerminated = (1 << 3),
    };

    bool isEmpty() const { return m_filters == FilterNone && m_app.isNull(); }

    Qt::CheckState filterValue(FilterFlag v) const;
    void setFilterValue(FilterFlag v, Qt::CheckState checkState);

    /* The program, null: any; it's matched by the search's SQL, not by isMatched() */
    const ConnApp &app() const { return m_app; }
    void setApp(const ConnApp &v) { m_app = v; }

    void clear();

    bool isMatched(const Conn &conn) const;

    bool operator==(const ConnListFilter &o) const = default;

private:
    quint8 m_filters = FilterNone;
    quint8 m_filterValues = FilterNone; // of the filtered flags only

    ConnApp m_app;
};

#endif // CONNLISTFILTER_H
