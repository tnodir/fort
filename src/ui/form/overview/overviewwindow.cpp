#include "overviewwindow.h"

#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <driver/drivermanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/firewallstateview.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/scenariolistmodel.h>
#include <user/iniuser.h>

#include "overviewcontroller.h"
#include "overviewmodel.h"

using namespace Fort;

namespace {

inline constexpr int cardsMargin = 10;
inline constexpr int cardsSpacing = 10;

QFrame *createCard(QWidget *content, int margin)
{
    auto layout = ControlUtil::createVLayout(margin);
    layout->addWidget(content);

    auto card = new QFrame();
    card->setFrameShape(QFrame::StyledPanel);
    card->setBackgroundRole(QPalette::Base);
    card->setAutoFillBackground(true);
    card->setLayout(layout);

    return card;
}

}

OverviewWindow::OverviewWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new OverviewController(this))
{
    setupUi();
    setupController();

    setupFormWindow();
}

QString OverviewWindow::iniGroup() const
{
    return IniUser::overviewWindowGroup();
}

OverviewModel *OverviewWindow::overviewModel() const
{
    return ctrl()->overviewModel();
}

void OverviewWindow::saveWindowState(bool /*wasVisible*/)
{
    saveIniWindowGeometry();

    confManager()->saveIniUser();
}

void OverviewWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(500, 400));
}

void OverviewWindow::setupController()
{
    ctrl()->initialize();

    setupStateChanged();
    setupProblemsChanged();

    connect(ctrl(), &OverviewController::retranslateUi, this, &OverviewWindow::retranslateUi);

    retranslateUi();
}

void OverviewWindow::setupStateChanged()
{
    const auto updateState = [&] { m_stateView->updateState(); };

    connect(confManager(), &ConfManager::confChanged, this, updateState);

    auto driverManager = Fort::driverManager();
    connect(driverManager, &DriverManager::errorCodeChanged, this, updateState);
    connect(driverManager, &DriverManager::isDeviceOpenedChanged, this, updateState);

    auto scenarioListModel = Fort::scenarioListModel();
    connect(scenarioListModel, &ScenarioListModel::modelReset, this, updateState);
    connect(scenarioListModel, &ScenarioListModel::dataChanged, this, updateState);
}

void OverviewWindow::setupProblemsChanged()
{
    const auto refreshProblems = [&] {
        m_stackProblems->setCurrentWidget(overviewModel()->items().isEmpty()
                        ? m_noProblems
                        : static_cast<QWidget *>(m_problemsView));
    };

    refreshProblems();

    connect(overviewModel(), &OverviewModel::modelReset, this, refreshProblems);

    // The docked window gets the focus too
    connect(this, &OverviewWindow::aboutToShow, this,
            [&] { m_stackProblems->currentWidget()->setFocus(); });
}

void OverviewWindow::retranslateUi()
{
    this->unsetLocale();

    m_stateView->updateState();
    overviewModel()->reset();

    m_labelNoProblems->setText(tr("No problems"));

    this->setWindowTitle(tr("Overview"));
}

void OverviewWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // State
    setupStateView();

    // Problems
    setupStackProblems();

    auto cardsLayout = ControlUtil::createVLayout(cardsMargin);
    cardsLayout->setSpacing(cardsSpacing);
    cardsLayout->addWidget(createCard(m_stateView, /*margin=*/14));
    cardsLayout->addWidget(createCard(m_stackProblems, /*margin=*/10), 1);

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addLayout(cardsLayout, 1);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(400, 300);
}

QLayout *OverviewWindow::setupHeader()
{
    return ControlUtil::createHLayoutByWidgets({ /*stretch*/ nullptr, new HeaderButtons() });
}

void OverviewWindow::setupStateView()
{
    m_stateView = new FirewallStateView();
    m_stateView->setNamesWeight(QFont::Normal);
    m_stateView->setRowsSpacing(10);
}

void OverviewWindow::setupStackProblems()
{
    setupTableProblems();
    m_noProblems = setupNoProblems();

    m_stackProblems = new QStackedWidget();
    m_stackProblems->addWidget(m_problemsView);
    m_stackProblems->addWidget(m_noProblems);
}

void OverviewWindow::setupTableProblems()
{
    m_problemsView = new TableView();
    m_problemsView->setObjectName("problemsView");
    m_problemsView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_problemsView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_problemsView->setFrameShape(QFrame::NoFrame);
    m_problemsView->setAlternatingRowColors(false);
    m_problemsView->setShowGrid(false);

    m_problemsView->setModel(overviewModel());

    auto header = m_problemsView->horizontalHeader();
    header->setStretchLastSection(true);
    header->hide();

    m_problemsView->verticalHeader()->hide();

    connect(m_problemsView, &TableView::activated, this,
            [&](const QModelIndex &index) { ctrl()->activateItem(index.row()); });
}

QWidget *OverviewWindow::setupNoProblems()
{
    auto icon = ControlUtil::createIconLabel(":/icons/tick.png", QSize(32, 32));

    m_labelNoProblems = ControlUtil::createLabel();

    auto layout = ControlUtil::createVLayout();
    layout->setSpacing(8);
    layout->addStretch();
    layout->addWidget(icon, 0, Qt::AlignHCenter);
    layout->addWidget(m_labelNoProblems, 0, Qt::AlignHCenter);
    layout->addStretch();

    return ControlUtil::wrapToWidget(layout);
}
