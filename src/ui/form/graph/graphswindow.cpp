#include "graphswindow.h"

#include <QHeaderView>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/graphlistmodel.h>
#include <user/inigraph.h>
#include <user/iniuser.h>
#include <util/window/widgetwindow.h>

#include "grapheditdialog.h"
#include "graphscontroller.h"

using namespace Fort;

namespace {

inline constexpr int GRAPHS_HEADER_VERSION = 1;

}

GraphsWindow::GraphsWindow(QWidget *parent) :
    ListWindow(new GraphsController(), new GraphListModel(), parent)
{
    listModel()->setParent(this);

    setupTableGraphsHeader();

    initialize();

    // Size
    this->setMinimumSize(300, 200);

    setupFormWindow(iniUser());
}

QString GraphsWindow::iniGroup() const
{
    return IniUser::graphsWindowGroup();
}

GraphsController *GraphsWindow::ctrl() const
{
    return static_cast<GraphsController *>(ListWindow::ctrl());
}

GraphListModel *GraphsWindow::graphListModel() const
{
    return static_cast<GraphListModel *>(listModel());
}

void GraphsWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setGraphsHeader(header->saveState());
    iniUser.setGraphsHeaderVersion(GRAPHS_HEADER_VERSION);

    confManager()->saveIniUser();
}

void GraphsWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(500, 400));

    if (iniUser.graphsHeaderVersion() == GRAPHS_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.graphsHeader());
    }
}

int GraphsWindow::listMaxCount() const
{
    return IniGraph::maxCount;
}

bool GraphsWindow::isItemRemovable(int row) const
{
    // The main graph is always present
    return graphListModel()->graphRowAt(row).graphId != 0;
}

QString GraphsWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected graph?");
}

void GraphsWindow::addNewItem()
{
    const int graphId = iniUser().newGraphWindowId();
    if (graphId < 0)
        return;

    openGraphEditForm(graphId);
}

void GraphsWindow::editItem(int row)
{
    const auto &graphRow = graphListModel()->graphRowAt(row);

    openGraphEditForm(graphRow.graphId);
}

void GraphsWindow::deleteItem(int row)
{
    const auto &graphRow = graphListModel()->graphRowAt(row);

    ctrl()->removeGraph(graphRow.graphId);
}

void GraphsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Graphs"));
}

void GraphsWindow::setupTableGraphsHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(GraphListColumn::Name), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(GraphListColumn::Name), 250);
}

void GraphsWindow::openGraphEditForm(int graphId)
{
    auto dialog = new GraphEditDialog(ctrl(), graphId, this);
    ControlUtil::deleteOnClose(dialog);

    WidgetWindow::showWidget(dialog);
}
