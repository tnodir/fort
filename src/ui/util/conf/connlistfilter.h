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

    bool isEmpty() const { return m_filters == FilterNone && !hasGroupFilter() && m_app.isNull(); }

    Qt::CheckState filterValue(FilterFlag v) const;
    void setFilterValue(FilterFlag v, Qt::CheckState checkState);

    quint32 includeGroups() const { return m_includeGroups; }
    void setIncludeGroups(quint32 v) { m_includeGroups = v; }

    quint32 excludeGroups() const { return m_excludeGroups; }
    void setExcludeGroups(quint32 v) { m_excludeGroups = v; }

    Qt::CheckState noGroup() const { return m_noGroup; }
    void setNoGroup(Qt::CheckState v) { m_noGroup = v; }

    bool hasIncludeGroups() const { return m_includeGroups != 0 || m_noGroup == Qt::Checked; }
    bool hasExcludeGroups() const { return m_excludeGroups != 0 || m_noGroup == Qt::Unchecked; }
    bool hasGroupFilter() const { return hasIncludeGroups() || hasExcludeGroups(); }
    bool isGroupMatched(quint32 groupsMask) const;

    /* The program, null: any; it's matched by the search's SQL, not by isMatched() */
    const ConnApp &app() const { return m_app; }
    void setApp(const ConnApp &v) { m_app = v; }

    bool isMatched(const Conn &conn) const;

    bool operator==(const ConnListFilter &o) const = default;

private:
    quint8 m_filters = FilterNone;
    quint8 m_filterValues = FilterNone; // of the filtered flags only
    Qt::CheckState m_noGroup = Qt::PartiallyChecked;
    quint32 m_includeGroups = 0;
    quint32 m_excludeGroups = 0;

    ConnApp m_app;
};

#endif // CONNLISTFILTER_H
