#ifndef CONFUTIL_H
#define CONFUTIL_H

#include <QObject>

#include <conf/rule.h>

class ConfUtil
{
public:
    static int zoneMaxCount();
    static int groupMaxCount();
    static int speedLimitMaxCount();
    static int proxyMaxCount();
    static int bindMaxCount();
    static int timePeriodMaxCount();

    static int ruleMaxCount();
    static int ruleGlobalMaxCount();
    static int ruleSetMaxCount();
    static int ruleDepthFilterMaxCount();
    static int ruleSetDepthMaxCount();

    static int wildcardPos(const QStringView path);
    static bool hasWildcard(const QString &path);

    static QString parseAppPath(const QStringView line, bool &isWild, bool &isPrefix);

    // The Program's text's lines of paths: not empty, not commented by "#"
    static QStringList appTextLines(const QString &text);
    // Is the normalized path listed by the Program's text: by a path, prefix or wildcard line
    static bool appTextPathMatched(const QStringList &lines, const QString &normPath);

    // The Program's Network Filters' text: the filters' lines, then the Terminating Rule's line
    // after the "# Terminating" comment line, e.g. "Act(Block):Opt(Alert)".
    // Its Rule has the filters' lines as the text and the Terminating Rule's flags.
    static void parseAppFiltersText(const QString &filtersText, Rule &rule);
    static QString appFiltersText(const Rule &rule);

    // The filters of the Program's filters' text: separated by the ";" line, as a filter may be
    // of several lines
    static QStringList splitAppFilters(const QString &filtersText);
    static QString joinAppFilters(const QStringList &filters);
    static bool hasAppFiltersSeparator(const QString &text);

    // The Rules' ids by the SQL's group_concat(), e.g. "1,2,3"
    static RuleSetList parseRuleSetIds(const QString &idsText);
};

#endif // CONFUTIL_H
