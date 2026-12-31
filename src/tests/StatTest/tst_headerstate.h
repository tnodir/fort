#pragma once

#include <QAbstractTableModel>
#include <QHeaderView>
#include <QSet>
#include <QTemporaryDir>

#include <googletest.h>

#include <form/controls/headerstate.h>
#include <model/activitytreemodel.h>
#include <model/applistmodel.h>
#include <model/appstatmodel.h>
#include <model/bindlistmodel.h>
#include <model/connhistorymodel.h>
#include <model/connlistmodel.h>
#include <model/graphlistmodel.h>
#include <model/grouplistmodel.h>
#include <model/proxylistmodel.h>
#include <model/publisherlistmodel.h>
#include <model/rulelistmodel.h>
#include <model/scenariolistmodel.h>
#include <model/servicelistmodel.h>
#include <model/speedlimitlistmodel.h>
#include <model/timeperiodlistmodel.h>
#include <model/trafhistorymodel.h>
#include <model/zonelistmodel.h>
#include <user/usersettings.h>
#include <util/ioc/ioccontainer.h>

class HeaderStateTest : public Test
{
protected:
    class Model : public QAbstractTableModel
    {
    public:
        explicit Model(const QStringList &ids) : m_ids(ids) { }

        int rowCount(const QModelIndex & = {}) const override { return 0; }
        int columnCount(const QModelIndex & = {}) const override { return m_ids.size(); }
        QVariant data(const QModelIndex &, int) const override { return {}; }

        QVariant headerData(int section, Qt::Orientation, int role) const override
        {
            return (role == TableItemModel::ColumnIdRole) ? m_ids.at(section) : QVariant();
        }

    private:
        const QStringList m_ids;
    };

    // As a window's setup: the sections are 100, 101… wide
    class Header : public QHeaderView
    {
    public:
        explicit Header(const QStringList &ids) : QHeaderView(Qt::Horizontal), m_model(ids)
        {
            setModel(&m_model);
            setSectionsMovable(true);
            setSortIndicatorShown(true);
            setSortIndicator(0, Qt::AscendingOrder);
            setStretchLastSection(true);

            for (int i = 0; i < count(); ++i) {
                resizeSection(i, 100 + i);
            }
        }

    private:
        Model m_model;
    };

    class IniUserSettings : public UserSettings
    {
    public:
        explicit IniUserSettings(const QString &filePath) { setupIni(filePath); }
    };

    // "id:width" by the positions, "-" of a hidden one
    static QString columnsText(const HeaderState &state)
    {
        QStringList list;
        for (const auto &column : state.columns()) {
            list << (column.hidden ? "-" : "") + column.id + ':' + QString::number(column.width);
        }
        return list.join(' ');
    }

    static QString columnsText(const QHeaderView &header)
    {
        return columnsText(HeaderState::fromHeader(&header));
    }

    static HeaderState savedState(const QHeaderView &header)
    {
        return HeaderState::fromJson(HeaderState::fromHeader(&header).toJson());
    }

    static QStringList modelColumnIds(const QAbstractItemModel &model)
    {
        QStringList list;
        for (int i = 0; i < model.columnCount(); ++i) {
            list << model.headerData(i, Qt::Horizontal, TableItemModel::ColumnIdRole).toString();
        }
        return list;
    }
};

TEST_F(HeaderStateTest, saveRestore)
{
    Header a({ "A", "B", "C", "D" });
    a.setSectionHidden(1, true);
    a.resizeSection(1, 211);
    a.resizeSection(3, 233);
    a.moveSection(3, 0);
    a.setSortIndicator(2, Qt::DescendingOrder);

    ASSERT_EQ(columnsText(a), QString("D:233 A:100 -B:211 C:102"));

    Header b({ "A", "B", "C", "D" });
    savedState(a).applyTo(&b);

    ASSERT_EQ(columnsText(b), columnsText(a));
    ASSERT_TRUE(b.stretchLastSection());
    ASSERT_EQ(b.sortIndicatorSection(), 2);
    ASSERT_EQ(b.sortIndicatorOrder(), Qt::DescendingOrder);

    a.setStretchLastSection(false);
    savedState(a).applyTo(&b);

    ASSERT_FALSE(b.stretchLastSection());
}

TEST_F(HeaderStateTest, stretchedLastWidth)
{
    Header a({ "A", "B" });
    a.resize(1000, 20);
    a.show();
    QCoreApplication::processEvents();
    ASSERT_GT(a.sectionSize(1), 500);

    ASSERT_EQ(columnsText(a), QString("A:100 B:101"));

    // Of the view itself, not only of its saved state
    savedState(a).applyTo(&a);
    ASSERT_GT(a.sectionSize(1), 500);
    ASSERT_EQ(columnsText(a), QString("A:100 B:101"));
}

TEST_F(HeaderStateTest, changedColumns)
{
    Header a({ "A", "Old", "B", "C" });
    a.resizeSection(2, 222);
    a.moveSection(3, 0);
    a.setSortIndicator(3, Qt::DescendingOrder);
    ASSERT_EQ(columnsText(a), QString("C:103 A:100 Old:101 B:222"));

    // The new columns stay after their left neighbors, with their own width and visibility
    Header b({ "New1", "A", "New2", "New3", "B", "C" });
    b.setSectionHidden(3, true);
    savedState(a).applyTo(&b);

    ASSERT_EQ(columnsText(b), QString("New1:100 C:103 A:100 New2:102 -New3:103 B:222"));
    ASSERT_EQ(b.sortIndicatorSection(), 5);
    ASSERT_EQ(b.sortIndicatorOrder(), Qt::DescendingOrder);
}

TEST_F(HeaderStateTest, changedOrder)
{
    Header a({ "A", "B", "C" });
    a.resizeSection(0, 200);
    a.setSectionHidden(1, true);

    // The columns weren't moved by the user: the model's new order
    Header b({ "C", "A", "B" });
    savedState(a).applyTo(&b);

    ASSERT_EQ(columnsText(b), QString("C:102 A:200 -B:101"));
    ASSERT_FALSE(b.sectionsMoved());

    a.moveSection(1, 0);
    savedState(a).applyTo(&b);

    ASSERT_EQ(columnsText(b), QString("-B:101 A:200 C:102"));
}

TEST_F(HeaderStateTest, removedSortColumn)
{
    Header a({ "A", "B", "Old" });
    a.setSortIndicator(2, Qt::DescendingOrder);

    Header b({ "A", "B" });
    b.setSortIndicator(1, Qt::AscendingOrder);
    savedState(a).applyTo(&b);

    ASSERT_EQ(b.sortIndicatorSection(), 1);
    ASSERT_EQ(b.sortIndicatorOrder(), Qt::AscendingOrder);
}

TEST_F(HeaderStateTest, removedOnlyVisibleColumn)
{
    Header a({ "A", "B", "Old" });
    a.setSectionHidden(0, true);
    a.setSectionHidden(1, true);

    Header b({ "A", "B" });
    savedState(a).applyTo(&b);

    ASSERT_EQ(columnsText(b), QString("A:100 -B:101"));
}

TEST_F(HeaderStateTest, fixedColumns)
{
    Header a({ "A", "B", "C" });
    a.setSectionResizeMode(1, QHeaderView::Fixed);
    a.moveSection(2, 0);

    ASSERT_EQ(columnsText(a), QString("C:102 A:100 B:0"));

    // A changed default width and the default order
    Header b({ "A", "B", "C" });
    b.resizeSection(1, 40);
    b.setSectionResizeMode(1, QHeaderView::Fixed);
    b.setSectionsMovable(false);
    savedState(a).applyTo(&b);

    ASSERT_EQ(b.sectionSize(1), 40);
    ASSERT_EQ(b.visualIndex(2), 2);
}

TEST_F(HeaderStateTest, badState)
{
    Header a({ "A", "B" });
    a.setSectionHidden(1, true);

    for (const char *text : { "", "x", "[]", "{}", R"({"columns":[]})", R"({"columns":[1,{}]})",
                 R"({"moved":true,"columns":[{"id":"X"},{"id":"A"},{"id":"A"}]})" }) {
        HeaderState::fromJson(text).applyTo(&a);

        ASSERT_EQ(columnsText(a), QString("A:100 -B:101")) << text;
    }
}

TEST_F(HeaderStateTest, oldPrograms)
{
    const QStringList oldIds = { "Name", "Zones", "Filters", "Rule", "Groups", "Group",
        "SpeedLimits", "Proxy", "Bind", "Scheduled", "Action", "FilePath", "CreationTime",
        "Notes" };

    Header a(oldIds);
    a.resizeSection(12, 312);
    a.setSectionHidden(13, true);
    a.setSortIndicator(12, Qt::DescendingOrder);

    AppListModel model;
    const QStringList ids = modelColumnIds(model);

    Header b(ids);
    b.setSectionHidden(ids.indexOf("Publisher"), true);
    b.setSectionHidden(ids.indexOf("VirusTotal"), true);

    HeaderState::fromOldHeader(&b, "appsHeader", 20, a.saveState()).applyTo(&b);

    const QString text = columnsText(b);
    ASSERT_TRUE(text.endsWith(
            " FilePath:111 -Publisher:112 -VirusTotal:113 -Notes:113 CreationTime:312"))
            << text.toStdString();
    ASSERT_EQ(b.sortIndicatorSection(), ids.indexOf("CreationTime"));

    // The columns moved by the user keep their order
    a.moveSection(11, 0);
    HeaderState::fromOldHeader(&b, "appsHeader", 20, a.saveState()).applyTo(&b);

    const QString movedText = columnsText(b);
    ASSERT_TRUE(movedText.startsWith("FilePath:111 -Publisher:112 -VirusTotal:113 Name:100 "))
            << movedText.toStdString();
    ASSERT_TRUE(movedText.endsWith(" CreationTime:312 -Notes:113")) << movedText.toStdString();

    // The other version, the development builds' columns of the same version
    ASSERT_TRUE(HeaderState::fromOldHeader(&b, "appsHeader", 19, a.saveState()).isEmpty());
    ASSERT_TRUE(HeaderState::fromOldHeader(&b, "appsHeader", 20, b.saveState()).isEmpty());
    ASSERT_TRUE(HeaderState::fromOldHeader(&b, "appsHeader", 20, {}).isEmpty());
}

TEST_F(HeaderStateTest, models)
{
    QTemporaryDir tempDir;
    IniUserSettings userSettings(tempDir.filePath("test.user.ini"));

    IocContainer ioc;
    ioc.pinToThread();
    ioc.set<UserSettings>(userSettings);

    const auto check = [](const QAbstractItemModel &model) {
        const QStringList ids = modelColumnIds(model);

        ASSERT_FALSE(ids.isEmpty());
        ASSERT_FALSE(ids.contains(QString()));
        ASSERT_EQ(QSet<QString>(ids.begin(), ids.end()).size(), ids.size());
    };

    // The columns of v3.22.9: its states are read by the model's current ones. A changed table
    // needs its old names in oldHeaderColumnIds()
    const auto checkOld = [&](const QAbstractItemModel &model, const char *oldName, int oldVersion,
                                  const char *oldIds) {
        check(model);

        const QStringList ids = modelColumnIds(model);
        ASSERT_EQ(ids.join(' '), QString(oldIds)) << oldName;

        Header a(ids);
        ASSERT_FALSE(HeaderState::fromOldHeader(&a, oldName, oldVersion, a.saveState()).isEmpty())
                << oldName;
    };

    check(AppListModel());
    check(PublisherListModel());

    checkOld(RuleListModel(), "rulesHeader", 5, "Name Terminate TimePeriod ModTime");
    checkOld(ZoneListModel(), "zonesHeader", 3, "Name Source Addresses LastDownload LastSuccess");
    checkOld(GroupListModel(), "groupsHeader", 1, "Name ModTime");
    checkOld(SpeedLimitListModel(), "speedLimitsHeader", 2, "Name Queue Dropped Direction ModTime");
    checkOld(ProxyListModel(), "proxiesHeader", 2, "Name Type Address State ModTime");
    checkOld(BindListModel(), "bindsHeader", 1, "Name Adapter Address ModTime");
    checkOld(TimePeriodListModel(), "timePeriodsHeader", 1, "Name Intervals ModTime");
    checkOld(ScenarioListModel(), "scenariosHeader", 2,
            "Name BlockTraffic FilterMode DefaultProxy Groups ModTime");
    checkOld(ServiceListModel(), "servicesHeader", 3,
            "ServiceName DisplayName ProcessId CommandLine");
    checkOld(GraphListModel(), "graphsHeader", 1, "Name GraphType");
    checkOld(ActivityTreeModel(), "header", 5,
            "Program ProcessId Parent Protocol LocalAddress LocalPort RemoteAddress RemotePort"
            " HostName Country Direction Reason DownloadSpeed UploadSpeed DownloadTotal UploadTotal"
            " Connections Time");
    checkOld(ConnListModel(), "connListHeader", 8,
            "Program FileName FilePath ProcessId Protocol LocalHostName LocalIp LocalPort"
            " RemoteHostName RemoteIp RemotePort Country Direction Action Reason Time");
    checkOld(ConnHistoryModel(), "connsHeader", 2,
            "Program FileName FilePath ProcessId Protocol LocalIp LocalPort RemoteHostName RemoteIp"
            " RemotePort Country Direction Reason Download Upload Sum Duration Time");
    checkOld(TrafHistoryModel(), "trafHeader", 1,
            "Program HostName Port Protocol Direction Download Upload Sum");
    checkOld(AppStatModel(), "appListHeader", 1, "Program Download Upload");
}
