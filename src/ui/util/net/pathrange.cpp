#include "pathrange.h"

#include <common/fortconf.h>

#include <util/conf/confdata.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>

namespace {

quint8 pathType(bool isWild, bool isPrefix)
{
    if (isWild)
        return FORT_RULE_FILTER_PATH_TYPE_WILD;

    return isPrefix ? FORT_RULE_FILTER_PATH_TYPE_PREFIX : FORT_RULE_FILTER_PATH_TYPE_EXACT;
}

QString pathText(const PathRangeEntry &entry)
{
    switch (entry.type) {
    case FORT_RULE_FILTER_PATH_TYPE_PREFIX:
        return entry.path + "**";
    case FORT_RULE_FILTER_PATH_TYPE_WILD:
        return ConfUtil::hasWildcard(entry.path) ? entry.path : '^' + entry.path;
    default:
        return entry.path;
    }
}

}

PathRange::PathRange(QObject *parent) : ValueRange(parent) { }

bool PathRange::isEmpty() const
{
    return m_entries.isEmpty();
}

bool PathRange::checkSize() const
{
    return m_entries.size() <= USHRT_MAX // path_n
            && m_pathLenMax <= int(FORT_RULE_FILTER_PATH_LEN_MAX);
}

int PathRange::sizeToWrite() const
{
    return int(FORT_CONF_RULE_FILTER_PATH_SIZE(m_entriesSize));
}

void PathRange::clear()
{
    ValueRange::clear();

    m_pathLenMax = 0;
    m_entriesSize = 0;
    m_entries.clear();
}

void PathRange::toList(QStringList &list) const
{
    for (const auto &entry : m_entries) {
        list << pathText(entry);
    }
}

bool PathRange::fromList(const StringViewList &list, bool /*sort*/)
{
    clear();

    return parseLines(list, [&](const QStringView line) {
        addPath(line);
        return true;
    });
}

void PathRange::write(ConfData &confData) const
{
    confData.writePathRange(*this);
}

void PathRange::addPath(const QStringView line)
{
    bool isWild = false;
    bool isPrefix = false;
    const QString path =
            FileUtil::normalizePath(ConfUtil::parseAppPath(line.trimmed(), isWild, isPrefix));

    const int pathLen = path.size();

    m_pathLenMax = qMax(m_pathLenMax, pathLen);
    m_entriesSize += int(FORT_CONF_RULE_FILTER_PATH_ENTRY_SIZE(pathLen));

    m_entries.append({ .type = pathType(isWild, isPrefix), .path = path });
}
