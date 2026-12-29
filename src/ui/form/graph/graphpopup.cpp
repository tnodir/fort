#include "graphpopup.h"

#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QScreen>

#include <algorithm>

#include <activity/activitymanager.h>
#include <conf/confappmanager.h>
#include <conf/firewallconf.h>
#include <form/controls/controlutil.h>
#include <form/graph/graphbasewindow.h>
#include <fortglobal.h>
#include <model/applistmodeldata.h>
#include <model/connlistmodel.h>
#include <stat/statmanager.h>
#include <util/dateutil.h>
#include <util/formatutil.h>
#include <util/iconcache.h>
#include <util/net/myipfetcher.h>

using namespace Fort;

namespace {

inline constexpr int topAppsCount = 7;

inline constexpr int appIconSize = 16;
inline constexpr QSize flagIconSize(16, 16);
inline constexpr int maxNameChars = 32;

enum PopupColumn : qint8 {
    ColumnIcon = 0,
    ColumnName,
    ColumnIn,
    ColumnOut,
    ColumnCount,
};

QList<Qt::Edge> sideEdges(const QList<GraphSide> &sides)
{
    // Sync with GraphSide
    constexpr Qt::Edge edges[] = {
        Qt::TopEdge,
        Qt::BottomEdge,
        Qt::LeftEdge,
        Qt::RightEdge,
    };
    static_assert(std::size(edges) == GraphSideCount);

    QList<Qt::Edge> list;
    list.reserve(sides.size());

    for (const GraphSide side : sides) {
        list.append(edges[side]);
    }

    return list;
}

QLabel *createValueLabel()
{
    auto c = ControlUtil::createLabel();
    c->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return c;
}

QWidget *createHeaderLabel(const QString &iconPath, const QString &text)
{
    auto iconLabel = ControlUtil::createIconLabel(iconPath, QSize(appIconSize, appIconSize));
    auto textLabel = ControlUtil::createLabel(text);

    auto layout = ControlUtil::createHLayoutByWidgets({ iconLabel, textLabel }, /*margin=*/0);
    layout->setSpacing(2);

    return ControlUtil::wrapToWidget(layout);
}

qint64 otherBits(quint64 totalBits, qint64 topBits)
{
    return qMax(qint64(totalBits) - topBits, qint64(0));
}

// The top, then the shown Programs gone from it, without speeds, up to the rows' count
QList<ActivityAppSpeed> withGoneApps(
        const QList<ActivityAppSpeed> &topApps, const QList<ActivityAppSpeed> &shownApps)
{
    QList<ActivityAppSpeed> apps = topApps;

    for (const ActivityAppSpeed &shown : shownApps) {
        if (apps.size() >= topAppsCount)
            break;

        const ActivityAppKey key = shown.appKey();
        const bool inTop = std::any_of(topApps.cbegin(), topApps.cend(),
                [&](const ActivityAppSpeed &app) { return app.appKey() == key; });
        if (inTop)
            continue;

        apps.append({ .appId = shown.appId, .procPath = shown.procPath });
    }

    return apps;
}

}

GraphPopup::GraphPopup(GraphBaseWindow *graphWindow, const QList<ActivityAppSpeed> &apps) :
    m_graphWindow(graphWindow), m_apps(apps)
{
    setupUi();
    setupRefresh();
}

void GraphPopup::showPopup()
{
    updateTraffic();
    updateTopApps();
    updateMyIp();

    growSize();

    show();
}

void GraphPopup::setupUi()
{
    auto layout = new QGridLayout();
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setHorizontalSpacing(10);
    layout->setColumnStretch(ColumnName, 1);
    layout->setSizeConstraint(QLayout::SetNoConstraint); // the minimum size is growSize()'s

    setupHeader(layout);
    setupRows(layout);

    if (m_graphWindow->popupMyIp()) {
        setupMyIpRow(layout);
    }

    setLayout(layout);

    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus
            | Qt::WindowTransparentForInput
            | (m_graphWindow->popupOnTop() ? Qt::WindowStaysOnTopHint : Qt::Widget));

    // Created with the graph's scale
    setScreen(m_graphWindow->screen());
}

void GraphPopup::setupHeader(QGridLayout *layout)
{
    auto *labelIn = createHeaderLabel(ConnListModel::trafficIconPath(/*inbound=*/true), tr("In"));
    auto *labelOut =
            createHeaderLabel(ConnListModel::trafficIconPath(/*inbound=*/false), tr("Out"));

    layout->addWidget(labelIn, 0, ColumnIn, Qt::AlignRight);
    layout->addWidget(labelOut, 0, ColumnOut, Qt::AlignRight);
}

void GraphPopup::setupRows(QGridLayout *layout)
{
    int rowIndex = 1;

    m_todayRow = createRow(layout, rowIndex++, /*withIcon=*/false);
    m_todayRow.nameLabel->setText(tr("Today"));

    m_monthRow = createRow(layout, rowIndex++, /*withIcon=*/false);
    m_monthRow.nameLabel->setText(tr("Month"));

    m_statSeparator = ControlUtil::createHSeparator();
    layout->addWidget(m_statSeparator, rowIndex++, 0, 1, ColumnCount);

    for (int i = 0; i < topAppsCount; ++i) {
        m_appRows.append(createRow(layout, rowIndex++, /*withIcon=*/true));
    }

    m_otherRow = createRow(layout, rowIndex++, /*withIcon=*/false);
    m_otherRow.nameLabel->setText(tr("Other"));

    // Keeps the rows at the top, when there are fewer of them than the popup's height fits
    layout->setRowStretch(rowIndex, 1);
}

void GraphPopup::setupMyIpRow(QGridLayout *layout)
{
    auto nameLabel = ControlUtil::createLabel(tr("My IP"));

    m_myIpFlag = ControlUtil::createIconLabel(flagIconSize);
    m_myIpText = ControlUtil::createLabel();

    // Out of the columns: a long location would widen the traffic's ones
    auto rowLayout = new QHBoxLayout();
    rowLayout->setSpacing(layout->horizontalSpacing());
    rowLayout->addWidget(nameLabel, 0, Qt::AlignTop);
    rowLayout->addWidget(m_myIpFlag, 0, Qt::AlignTop);
    rowLayout->addWidget(m_myIpText, 1);

    // Under the stretched row, at the popup's bottom
    const int rowIndex = layout->rowCount();
    layout->addWidget(ControlUtil::createHSeparator(), rowIndex, 0, 1, ColumnCount);
    layout->addLayout(rowLayout, rowIndex + 1, 0, 1, ColumnCount);

    connect(myIpFetcher(), &MyIpFetcher::fetched, this, &GraphPopup::updateMyIp);
}

void GraphPopup::setupRefresh()
{
    connect(statManager(), &StatManager::trafficAdded, this, &GraphPopup::updateTraffic);
    connect(activityManager(), &ActivityManager::activityChanged, this, &GraphPopup::updateTopApps);

    connect(m_graphWindow, &GraphBaseWindow::positionChanged, this, &GraphPopup::updatePlacement);
    connect(m_graphWindow, &GraphBaseWindow::sizeChanged, this, &GraphPopup::updatePlacement);
}

void GraphPopup::updateTraffic()
{
    updateStatRows();
    updateOtherSpeed();
    updateSize();
}

void GraphPopup::updateTopApps()
{
    const QList<ActivityAppSpeed> topApps = activityManager()->topApps(topAppsCount);

    m_apps = withGoneApps(topApps, m_apps);

    m_topInBits = 0;
    m_topOutBits = 0;

    for (int i = 0; i < topAppsCount; ++i) {
        const Row &row = m_appRows[i];
        const bool visible = (i < m_apps.size());

        if (visible) {
            fillAppRow(row, m_apps[i], /*active=*/i < topApps.size());
        }

        setRowVisible(row, visible);
    }

    updateOtherSpeed();
    updateSize();
}

// The shown graph requests the address for its flag
void GraphPopup::updateMyIp()
{
    if (!m_myIpText)
        return;

    const MyIpInfo &info = myIpFetcher()->info();

    m_myIpFlag->setPixmap(IconCache::pixmap(info.flagIconPath(), flagIconSize));
    m_myIpText->setText(info.text());

    layout()->activate(); // else a nested layout's size is of the old texts

    updateSize();
}

// Hidden without the statistics, dimmed out of its Active Period
void GraphPopup::updateStatRows()
{
    const bool logStat = conf().logStat();

    setRowVisible(m_todayRow, logStat);
    setRowVisible(m_monthRow, logStat);
    m_statSeparator->setVisible(logStat);

    if (!logStat)
        return;

    auto statManager = Fort::statManager();

    const bool isActivePeriod = statManager->isActivePeriod();

    setRowEnabled(m_todayRow, isActivePeriod);
    setRowEnabled(m_monthRow, isActivePeriod);

    setRowBytes(m_todayRow, statManager->getTrafficDay());
    setRowBytes(m_monthRow, statManager->getTrafficMonth());
}

// A Program gone from the top is dimmed, without speeds
void GraphPopup::fillAppRow(const Row &row, const ActivityAppSpeed &appSpeed, bool active)
{
    const qint64 appId = appSpeed.appId;
    const App app = (appId != 0) ? confAppManager()->appById(appId) : App();

    const QString name = AppListModelData::appNameOf(app, appSpeed.procPath);
    const QIcon icon = AppListModelData::appIconOf(app, appSpeed.procPath);

    const int maxNameWidth = row.nameLabel->fontMetrics().averageCharWidth() * maxNameChars;

    row.iconLabel->setPixmap(icon.pixmap(appIconSize));
    row.nameLabel->setText(
            row.nameLabel->fontMetrics().elidedText(name, Qt::ElideRight, maxNameWidth));

    setRowEnabled(row, active);

    if (!active) {
        setRowValues(row, {}, {});
        return;
    }

    const qint64 inBits = appSpeed.inSpeed * 8;
    const qint64 outBits = appSpeed.outSpeed * 8;

    setRowSpeeds(row, inBits, outBits);

    m_topInBits += inBits;
    m_topOutBits += outBits;
}

void GraphPopup::setRowSpeeds(const Row &row, qint64 inBits, qint64 outBits)
{
    const auto plot = m_graphWindow->plot();

    setRowValues(row, plot->formatSpeed(inBits), plot->formatSpeed(outBits));
}

void GraphPopup::updateOtherSpeed()
{
    // The graph's speed of the last complete second
    const GraphPoint point = m_graphWindow->plot()->pointAt(DateUtil::getUnixTime() - 1);

    setRowSpeeds(m_otherRow, otherBits(point.inBits, m_topInBits),
            otherBits(point.outBits, m_topOutBits));
}

void GraphPopup::updateSize()
{
    if (!isVisible())
        return;

    growSize();
}

void GraphPopup::growSize()
{
    adjustSize();
    setMinimumSize(size()); // never shrinks while shown, to not jump on each refresh

    updatePlacement();
}

void GraphPopup::updatePlacement()
{
    const QRect anchor = m_graphWindow->globalFrameGeometry();
    const QRect workRect = m_graphWindow->screen()->availableGeometry();

    const QList<Qt::Edge> edges = sideEdges(m_graphWindow->popupSides());

    move(popupRect(anchor, size(), edges, workRect).topLeft());
}

GraphPopup::Row GraphPopup::createRow(QGridLayout *layout, int rowIndex, bool withIcon)
{
    Row row;

    if (withIcon) {
        row.iconLabel = ControlUtil::createLabel();
        row.iconLabel->setFixedSize(appIconSize, appIconSize);
        row.iconLabel->setScaledContents(true);

        layout->addWidget(row.iconLabel, rowIndex, ColumnIcon);
    }

    row.nameLabel = ControlUtil::createLabel();
    row.inLabel = createValueLabel();
    row.outLabel = createValueLabel();

    // A row without the icon has the name in its place
    const int nameColumn = withIcon ? ColumnName : ColumnIcon;
    const int nameColumnSpan = ColumnIn - nameColumn;

    layout->addWidget(row.nameLabel, rowIndex, nameColumn, 1, nameColumnSpan);
    layout->addWidget(row.inLabel, rowIndex, ColumnIn);
    layout->addWidget(row.outLabel, rowIndex, ColumnOut);

    return row;
}

void GraphPopup::setRowBytes(const Row &row, const TrafBytes &bytes)
{
    setRowValues(row, FormatUtil::formatDataSize(bytes.inBytes),
            FormatUtil::formatDataSize(bytes.outBytes));
}

void GraphPopup::setRowValues(const Row &row, const QString &inText, const QString &outText)
{
    row.inLabel->setText(inText);
    row.outLabel->setText(outText);
}

void GraphPopup::setRowVisible(const Row &row, bool visible)
{
    if (row.iconLabel) {
        row.iconLabel->setVisible(visible);
    }
    row.nameLabel->setVisible(visible);
    row.inLabel->setVisible(visible);
    row.outLabel->setVisible(visible);
}

void GraphPopup::setRowEnabled(const Row &row, bool enabled)
{
    if (row.iconLabel) {
        row.iconLabel->setEnabled(enabled);
    }
    row.nameLabel->setEnabled(enabled);
    row.inLabel->setEnabled(enabled);
    row.outLabel->setEnabled(enabled);
}
