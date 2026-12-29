#include "scenarioswindow.h"

#include <QHeaderView>
#include <QMenu>

#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/scenariolistmodel.h>
#include <user/iniuser.h>
#include <util/iconcache.h>

#include "scenarioeditdialog.h"
#include "scenarioscontroller.h"

using namespace Fort;

namespace {

inline constexpr int SCENARIOS_HEADER_VERSION = 2;

}

ScenariosWindow::ScenariosWindow(QWidget *parent) :
    ListWindow(new ScenariosController(), scenarioListModel(), parent)
{
    setupEditMenu();
    setupTableScenariosHeader();

    initialize();

    setupFormWindow();
}

QString ScenariosWindow::iniGroup() const
{
    return IniUser::scenarioWindowGroup();
}

ScenariosController *ScenariosWindow::ctrl() const
{
    return static_cast<ScenariosController *>(ListWindow::ctrl());
}

void ScenariosWindow::saveWindowState(bool /*wasVisible*/)
{
    saveListWindowState("scenariosHeader", SCENARIOS_HEADER_VERSION);
}

void ScenariosWindow::restoreWindowState()
{
    restoreListWindowState("scenariosHeader", SCENARIOS_HEADER_VERSION, QSize(900, 500));
}

int ScenariosWindow::listMaxCount() const
{
    return Scenario::MaxCount;
}

bool ScenariosWindow::isItemRemovable(int row) const
{
    return scenarioIdAt(row) != Scenario::DefaultId;
}

QString ScenariosWindow::removeConfirmText() const
{
    const QString text = tr("Are you sure to remove selected scenario?");

    if (scenarioIdAt(listCurrentIndex()) != conf().scenarioId())
        return text;

    const QString activeText =
            tr("It's active: the default scenario will be switched on, the current values of the "
               "removed one will be lost.");

    const QString warning = ScenariosController::learntAppsDeletedWarning(Scenario::DefaultId);

    return text + "\n\n" + activeText + (warning.isEmpty() ? QString() : "\n\n" + warning);
}

void ScenariosWindow::addNewItem()
{
    openItemEditDialog(m_formScenarioEdit, ctrl(), confScenarioManager()->newScenario());
}

void ScenariosWindow::editItem(int row)
{
    const auto &scenarioRow = scenarioListModel()->scenarioRowAt(row);
    if (scenarioRow.isNull())
        return;

    openItemEditDialog(m_formScenarioEdit, ctrl(), scenarioRow);
}

void ScenariosWindow::deleteItem(int row)
{
    const quint8 scenarioId = scenarioIdAt(row);
    if (scenarioId == 0)
        return;

    ctrl()->deleteScenario(scenarioId);
}

void ScenariosWindow::retranslateUi()
{
    ListWindow::retranslateUi();

    m_actSwitch->setText(tr("Switch to Scenario"));
}

void ScenariosWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Scenarios"));
}

void ScenariosWindow::setupEditMenu()
{
    auto editMenu = listView()->menu();
    editMenu->addSeparator();

    m_actSwitch = editMenu->addAction(IconCache::icon(":/icons/tick.png"), QString());
    m_actSwitch->setObjectName("actSwitch");

    connect(m_actSwitch, &QAction::triggered, this, &ScenariosWindow::switchToSelectedScenario);

    connect(editMenu, &QMenu::aboutToShow, this, &ScenariosWindow::updateSwitchAction);
}

void ScenariosWindow::setupTableScenariosHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(ScenarioListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ScenarioListColumn::BlockTraffic), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ScenarioListColumn::FilterMode), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ScenarioListColumn::DefaultProxy), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ScenarioListColumn::Groups), QHeaderView::Fixed);
    header->setSectionResizeMode(int(ScenarioListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(ScenarioListColumn::Name), 200);
    header->resizeSection(int(ScenarioListColumn::BlockTraffic), 160);
    header->resizeSection(int(ScenarioListColumn::FilterMode), 160);
    header->resizeSection(int(ScenarioListColumn::DefaultProxy), 120);
    header->resizeSection(int(ScenarioListColumn::Groups), 30);
    header->resizeSection(int(ScenarioListColumn::ModTime), 130);
}

quint8 ScenariosWindow::scenarioIdAt(int row) const
{
    const auto &scenarioRow = scenarioListModel()->scenarioRowAt(row);

    return scenarioRow.isNull() ? 0 : scenarioRow.scenarioId;
}

void ScenariosWindow::switchToSelectedScenario()
{
    const auto &scenarioRow = scenarioListModel()->scenarioRowAt(listCurrentIndex());
    if (scenarioRow.isNull())
        return;

    const quint8 scenarioId = scenarioRow.scenarioId;

    const QString warning = ScenariosController::learntAppsDeletedWarning(scenarioId);
    if (warning.isEmpty()) {
        ctrl()->switchScenario(scenarioId);
        return;
    }

    windowManager()->showConfirmBox(
            this, [=, this] { ctrl()->switchScenario(scenarioId); },
            ScenariosController::switchQuestion(scenarioRow.displayName(), warning));
}

void ScenariosWindow::updateSwitchAction()
{
    const quint8 scenarioId = scenarioIdAt(listCurrentIndex());

    m_actSwitch->setEnabled(scenarioId != 0 && scenarioId != conf().scenarioId());
}
