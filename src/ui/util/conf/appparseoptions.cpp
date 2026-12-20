#include "appparseoptions.h"

namespace {

// The wildcard chars are less than any other char
int maskCharOrder(QChar c)
{
    switch (c.unicode()) {
    case '*':
        return 0;
    case '?':
        return 1;
    case '[':
        return 2;
    default:
        return 3 + c.unicode();
    }
}

int compareMaskPaths(const QString &l, const QString &r)
{
    const int n = qMin(l.size(), r.size());

    for (int i = 0; i < n; ++i) {
        const int diff = maskCharOrder(l.at(i)) - maskCharOrder(r.at(i));
        if (diff != 0)
            return diff;
    }

    return l.size() - r.size();
}

}

bool PublisherAppKey::operator<(const PublisherAppKey &o) const
{
    if (publisherId != o.publisherId) {
        return publisherId < o.publisherId;
    }

    // Descending, with the wildcard chars lowest: a narrower mask comes first
    const int diff = compareMaskPaths(path, o.path);
    if (diff != 0) {
        return diff > 0;
    }

    return !isTrusted && o.isTrusted; // the Program's mask wins
}

appdata_map_t &AppParseOptions::appsMap(bool isWild, bool isPrefix)
{
    return isWild ? wildAppsMap : (isPrefix ? prefixAppsMap : exeAppsMap);
}

quint32 &AppParseOptions::appsSize(bool isWild, bool isPrefix)
{
    return isWild ? wildAppsSize : (isPrefix ? prefixAppsSize : exeAppsSize);
}
