#ifndef ACTIVITYTREEDATA_H
#define ACTIVITYTREEDATA_H

#include <QVariant>

class AppNameCache;
class Conn;
struct ActivityFlowRow;
struct ActivityNode;
struct ActivityProcRow;

// The Activity tree's rows' values by column: the texts, icons, colors, fonts, tooltips and the
// order
class ActivityTreeData
{
public:
    static QVariant display(const ActivityNode *node, int column);
    static QVariant decoration(const ActivityNode *node, int column);
    static QVariant background(const ActivityNode *node, int column);
    static QVariant font(const ActivityNode *node, int column);
    static QVariant toolTip(const ActivityNode *node, int column);

    // The columns shown by the icons only, as in the Connections
    static bool isIconColumn(int column);

    // The nodes of one type: a level without the column's values is sorted by the ids only
    static int compare(
            const ActivityNode *a, const ActivityNode *b, int column, AppNameCache &appNames);

    // The order of the equal rows
    static int compareIds(const ActivityNode *a, const ActivityNode *b);

    static const ActivityFlowRow &flowRowOf(const ActivityNode *node);

    // The flow's connection with its process's path
    static Conn flowConnOf(const ActivityNode *node);

    // The process's row of a process or a flow, the first process's of a Program
    static ActivityProcRow procRowOf(const ActivityNode *node);
};

#endif // ACTIVITYTREEDATA_H
