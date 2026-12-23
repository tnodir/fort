#ifndef ACTIVITYTREEMODEL_H
#define ACTIVITYTREEMODEL_H

#include <QAbstractItemModel>
#include <QHash>
#include <QList>

#include <memory>

#include <appinfo/appnamecache.h>
#include <conf/app.h>
#include <util/textmatcher.h>
#include <util/triggertimer.h>

#include "activityhistory.h"
#include "activityservicenames.h"
#include "activitysnapshot.h"

enum class ActivityColumn : qint8 {
    Program = 0,
    ProcessId,
    Parent,
    Protocol,
    LocalAddress,
    LocalPort,
    RemoteAddress,
    RemotePort,
    HostName,
    Country,
    Direction,
    Reason,
    DownloadSpeed,
    UploadSpeed,
    DownloadTotal,
    UploadTotal,
    Connections,
    Time,
    Count,
};

enum class ActivityNodeType : qint8 {
    Root = 0,
    App,
    Proc,
    Flow,
};

struct ActivityGroupNode;

struct ActivityNode
{
    explicit ActivityNode(ActivityNodeType type) : type(type) { }
    virtual ~ActivityNode() = default;

    ActivityNodeType type = ActivityNodeType::Root;
    int pos = 0; // the row in the parent
    ActivityGroupNode *parent = nullptr;
};

// The children of one type: the Programs of the root, the processes of a Program, the flows of a
// process
struct ActivityGroupNode : ActivityNode
{
    explicit ActivityGroupNode(ActivityNodeType type) : ActivityNode(type) { }
    ~ActivityGroupNode() override { qDeleteAll(children); }

    ActivityTotals totals;
    QList<ActivityNode *> children;
};

struct ActivityAppNode : ActivityGroupNode
{
    ActivityAppNode() : ActivityGroupNode(ActivityNodeType::App) { }

    ActivityAppKey key;
    App app; // of a known Program, invalid when it's deleted
};

struct ActivityProcNode : ActivityGroupNode
{
    ActivityProcNode() : ActivityGroupNode(ActivityNodeType::Proc) { }

    ActivityProcRow row;
};

struct ActivityFlowNode : ActivityNode
{
    ActivityFlowNode() : ActivityNode(ActivityNodeType::Flow) { }

    ActivityFlowRow row;
};

// The live Programs with their processes and flows (or the processes alone, without the grouping),
// read from the Activity DB. The rows are synchronized by the flows' ids, so the expanded state is
// kept. Sorted on the header's click, again only when the names of the programs sorted by change.
class ActivityTreeModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    explicit ActivityTreeModel(QObject *parent = nullptr);
    ~ActivityTreeModel() override;

    // Reads the DB on its changes only while active
    void setActive(bool active);

    void refreshTexts();

    // The processes under their Programs, else at the top
    bool groupByApps() const { return m_groupByApps; }
    void setGroupByApps(bool v);

    // The processes without flows too
    bool allProcs() const { return m_allProcs; }
    void setAllProcs(bool v);

    // The history is kept only while enabled and active
    bool historyEnabled() const { return m_historyEnabled; }
    void setHistoryEnabled(bool v);

    // The history's seconds up to the time: of the index's row, of all the flows without it
    GraphPoints historyPoints(const QModelIndex &index, qint64 unixTime) const;

    // The flows matched by the text with their Programs and processes, and the processes without
    // flows matched by their paths and PIDs
    void setTextFilter(const QString &filter);

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    QModelIndex index(
            int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    static QString columnName(const ActivityColumn column);

    static bool isFlowIndex(const QModelIndex &index);

    // A flow's index, not a listening socket's
    static bool isConnIndex(const QModelIndex &index);

    // The flow's connection with its process's path
    static Conn flowConnAt(const QModelIndex &index);

    // The process's row of a process or a flow, the first process's of a Program
    static ActivityProcRow procRowAt(const QModelIndex &index);

    // The flows' lines in the indexes' order; the other rows and the listening sockets are skipped
    static QString flowsAsFilter(const QModelIndexList &indexes);

public slots:
    void refresh();

private:
    static ActivityNode *nodeOf(const QModelIndex &index);

    QVariant headerDataDecoration(int section) const;

    QModelIndex indexOfNode(const ActivityNode *node, int column = 0) const;

    void emitColumnsChanged(const ActivityNode *node, ActivityColumn first, ActivityColumn last);
    void emitAppNamesChanged(const ActivityAppNode *node);

    void applyTextFilter();

    void reloadApps();
    void refreshNames();
    void refreshHostNames();

    int compareNodes(const ActivityNode *a, const ActivityNode *b);
    bool lessNode(const ActivityNode *a, const ActivityNode *b);
    int childInsertRow(const ActivityGroupNode *parent, const ActivityNode *node);

    void sortChildren(ActivityGroupNode *parent);
    void sortAllChildren();
    void resortRows();

    void resetFromSnapshot(const ActivitySnapshot &snapshot, const ActivityShown &shown);
    void applySnapshot(const ActivitySnapshot &snapshot, const ActivityShown &shown);

    void clearNodes();

    ActivityGroupNode *procParentOf(const ActivityShownProc &proc) const;

    template<class Key, class Node, class Value>
    void removeVanishedNodes(QHash<Key, Node *> &nodes, const QHash<Key, Value> &shownValues);
    void addNewApps(const ActivityShown &shown);
    void addOrMoveProcs(const ActivityShown &shown);
    void syncTotals(const ActivityShown &shown);
    void syncFlows(const ActivitySnapshot &snapshot);

    void insertNode(ActivityGroupNode *parent, ActivityNode *node);
    void moveNode(ActivityNode *node, ActivityGroupNode *dst);
    void removeNode(ActivityNode *node);

    void updateProcRow(ActivityProcNode *node, const ActivityProcRow &row);
    void updateTotals(ActivityGroupNode *node, const ActivityTotals &totals);
    void updateFlow(ActivityFlowNode *node, const ActivityFlowRow &row);
    void addFlow(const ActivityFlowRow &row);

private:
    bool m_active = false;
    bool m_groupByApps = true;
    bool m_allProcs = false;
    bool m_historyEnabled = false;

    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    int m_sortColumn = -1;

    QString m_textFilter;
    TextMatcher m_textMatcher;
    TriggerTimer m_searchTimer;

    ActivityServiceNames m_serviceNames;

    ActivityHistory m_history;

    AppNameCache m_sortAppNames; // of the current order

    std::unique_ptr<ActivityGroupNode> m_root; // the invisible top

    QHash<ActivityAppKey, ActivityAppNode *> m_apps;
    QHash<quint32, ActivityProcNode *> m_procs;
    QHash<ActivityFlowKey, ActivityFlowNode *> m_flows;
};

#endif // ACTIVITYTREEMODEL_H
