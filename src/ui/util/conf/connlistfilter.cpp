#include "connlistfilter.h"

#include "conn.h"

namespace {

quint8 connFilterFlags(const Conn &conn)
{
    return (conn.blocked ? ConnListFilter::FilterBlocked : 0)
            | (conn.inbound ? ConnListFilter::FilterInbound : 0)
            | (conn.alerted ? ConnListFilter::FilterAlerted : 0)
            | (conn.terminated ? ConnListFilter::FilterTerminated : 0);
}

}

Qt::CheckState ConnListFilter::filterValue(FilterFlag v) const
{
    if ((m_filters & v) == 0)
        return Qt::PartiallyChecked;

    return (m_filterValues & v) != 0 ? Qt::Checked : Qt::Unchecked;
}

void ConnListFilter::setFilterValue(FilterFlag v, Qt::CheckState checkState)
{
    m_filters &= quint8(~v);
    m_filterValues &= quint8(~v);

    if (checkState != Qt::PartiallyChecked) {
        m_filters |= v;
    }

    if (checkState == Qt::Checked) {
        m_filterValues |= v;
    }
}

void ConnListFilter::clear()
{
    m_filters = FilterNone;
    m_filterValues = FilterNone;
    m_app = {};
}

bool ConnListFilter::isMatched(const Conn &conn) const
{
    return (connFilterFlags(conn) & m_filters) == m_filterValues;
}
