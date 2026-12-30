#include "progmainpage.h"

#include <QAction>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <form/controls/menubutton.h>
#include <form/controls/toolbutton.h>
#include <form/prog/programeditcontroller.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/appconnsearchmodel.h>
#include <util/fileutil.h>
#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/stringutil.h>

#include "proggeneralpage.h"
#include "progmorepage.h"
#include "prognetworkpage.h"
#include "progrulespage.h"

using namespace Fort;

namespace {

inline constexpr int generalTabIndex = 0;
inline constexpr int networkTabIndex = 1;
inline constexpr int rulesTabIndex = 2;
inline constexpr int moreTabIndex = 3;

}

ProgMainPage::ProgMainPage(ProgramEditController *ctrl, QWidget *parent) :
    ProgBasePage(ctrl, parent)
{
    setupUi();
    setupController();
}

QString ProgMainPage::helpSection() const
{
    return currentPage()->helpSection();
}

void ProgMainPage::selectTab(int index)
{
    m_tabWidget->setCurrentIndex(index);
}

void ProgMainPage::setPendingConnsWindowChecked(bool checked)
{
    m_actPendingConns->setChecked(checked);
}

void ProgMainPage::setPendingConnsCount(int count)
{
    m_pendingConnsCount = count;

    m_actPendingConns->setText(QString::number(count));

    updatePendingConnsVisible();
}

void ProgMainPage::setConnsWindowChecked(bool checked)
{
    m_actConns->setChecked(checked);
}

void ProgMainPage::addConnFilter(const Conn &conn)
{
    if (isNetworkTabEnabled()) {
        selectTab(networkTabIndex);
    }

    m_networkPage->openConnFilterForm(conn);
}

void ProgMainPage::saveAction(App::Action action)
{
    m_generalPage->saveAction(action);
}

void ProgMainPage::saveTimedAllow(int minutes)
{
    m_generalPage->saveTimedAllow(minutes);
}

void ProgMainPage::saveRule(const Rule &rule)
{
    if (!m_rulesPage->addRule(rule)) {
        selectTab(rulesTabIndex);
        emit editRequested();
        return;
    }

    saveAction(App::ActionAllow);
}

void ProgMainPage::addCornerButton(QToolButton *bt)
{
    m_cornerLayout->insertWidget(m_cornerLayout->indexOf(m_btConnections) + 1, bt);
}

void ProgMainPage::onValidateFields(bool &ok)
{
    for (int i = 0, n = m_tabWidget->count(); i < n; ++i) {
        const auto page = pageAt(i);
        if (!page->validateFields()) {
            selectTab(i);
            emit editRequested();
            return;
        }
    }

    ok = true;
}

void ProgMainPage::onFillApp(App &app)
{
    for (const auto page : std::as_const(m_pages)) {
        page->fillApp(app);
    }
}

void ProgMainPage::onPageInitialize(const App &app)
{
    setFilterTabsEnabled(!app.blocked);

    const bool canFilterApp = AppConnSearchModel::canFilterApp(app);

    m_actPendingConns->setEnabled(canFilterApp);
    m_actConns->setEnabled(canFilterApp);

    updateServiceVisible();

    selectTab(generalTabIndex);
}

void ProgMainPage::onRetranslateUi()
{
    m_tabWidget->setTabText(generalTabIndex, tr("General"));
    m_tabWidget->setTabText(networkTabIndex, tr("Network Filters"));
    retranslateRulesTabText();
    m_tabWidget->setTabText(moreTabIndex, tr("More"));

    m_actPendingConns->setToolTip(tr("Paused Connections"));
    m_actConns->setToolTip(tr("Connections"));

    m_btService->setText(tr("Service"));
    m_btOk->setText(tr("OK"));
    m_btCancel->setText(tr("Cancel"));
}

void ProgMainPage::retranslateRulesTabText()
{
    m_tabWidget->setTabText(
            rulesTabIndex, StringUtil::textWithCount(tr("Rules"), m_rulesPage->rulesCount()));
}

void ProgMainPage::setupController()
{
    connect(ctrl(), &ProgramEditController::validateFields, this, &ProgMainPage::onValidateFields);
    connect(ctrl(), &ProgramEditController::fillApp, this, &ProgMainPage::onFillApp);

    connect(ctrl(), &ProgramEditController::allowToggled, this,
            &ProgMainPage::setFilterTabsEnabled);
    connect(ctrl(), &ProgramEditController::isWildcardSwitched, this,
            &ProgMainPage::updateServiceVisible);

    connect(m_networkPage, &ProgNetworkPage::filterSaved, this, &ProgMainPage::onFilterSaved);
    connect(m_rulesPage, &ProgRulesPage::rulesCountChanged, this,
            &ProgMainPage::retranslateRulesTabText);
}

void ProgMainPage::setupUi()
{
    // Main Tab Bar
    setupTabBar();

    // Dialog buttons
    auto buttonsLayout = setupButtonsLayout();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(m_tabWidget);
    layout->addLayout(buttonsLayout);

    this->setLayout(layout);
}

void ProgMainPage::setupTabBar()
{
    m_generalPage = new ProgGeneralPage(ctrl());
    m_generalPage->setObjectName("generalPage");
    m_networkPage = new ProgNetworkPage(ctrl());
    m_networkPage->setObjectName("networkPage");
    m_rulesPage = new ProgRulesPage(ctrl());
    m_rulesPage->setObjectName("rulesPage");
    auto morePage = new ProgMorePage(ctrl());

    m_pages = { m_generalPage, m_networkPage, m_rulesPage, morePage };

    m_tabWidget = new QTabWidget();
    m_tabWidget->setObjectName("tabWidget");
    m_tabWidget->addTab(m_generalPage, QString());
    m_tabWidget->addTab(m_networkPage, QString());
    m_tabWidget->addTab(m_rulesPage, QString());
    m_tabWidget->addTab(morePage, QString());

    // Paused Connections button: with their count
    m_actPendingConns = new QAction(IconCache::icon(":/icons/pause.png"), QString(), this);
    m_actPendingConns->setCheckable(true);

    m_btPendingConns = ControlUtil::createFlatToolButton(QString());
    m_btPendingConns->setObjectName("btPendingConns");
    m_btPendingConns->setDefaultAction(m_actPendingConns);

    setPendingConnsCount(0);

    connect(m_actPendingConns, &QAction::triggered, this, &ProgMainPage::pendingConnsWindowToggled);
    connect(m_actPendingConns, &QAction::toggled, this, &ProgMainPage::updatePendingConnsVisible);

    // Connections button
    m_actConns =
            new QAction(IconUtil::checkableIcon(":/icons/disconnect.png", ":/icons/connect.png"),
                    QString(), this);
    m_actConns->setCheckable(true);

    m_btConnections = ControlUtil::createIconToolButton(QString());
    m_btConnections->setObjectName("btConnections");
    m_btConnections->setDefaultAction(m_actConns);

    connect(m_actConns, &QAction::triggered, this, &ProgMainPage::connsWindowToggled);

    // Menu button
    m_btMenu = new MenuButton();
    m_btMenu->setObjectName("btMenu");

    m_cornerLayout = ControlUtil::createHLayoutByWidgets(
            { m_btPendingConns, m_btConnections, ControlUtil::createVSeparator(), m_btMenu },
            /*margin=*/0);

    auto cornerWidget = new QWidget();
    cornerWidget->setLayout(m_cornerLayout);

    m_tabWidget->setCornerWidget(cornerWidget);

    connect(m_tabWidget, &QTabWidget::currentChanged, this,
            [&](int tabIndex) { pageAt(tabIndex)->onPageActivated(); });
}

QLayout *ProgMainPage::setupButtonsLayout()
{
    // Service
    m_btService = ControlUtil::createFlatToolButton(":/icons/windows-48.png",
            [&] { windowManager()->showServicesWindowService(svcHostServiceName()); });
    m_btService->setObjectName("btService");

    // OK
    m_btOk = ControlUtil::createButton(QString(), [&] { ctrl()->saveChanges(); });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Cancel
    m_btCancel = ControlUtil::createButton(QString(), [&] { ctrl()->closeWindow(); });
    m_btCancel->setObjectName("btCancel");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btService, /*stretch*/ nullptr, m_btOk, m_btCancel });

    return layout;
}

bool ProgMainPage::isNetworkTabEnabled() const
{
    // Enabled unless the action is Block or Kill Process
    return m_tabWidget->isTabEnabled(networkTabIndex);
}

void ProgMainPage::setFilterTabsEnabled(bool enabled)
{
    m_tabWidget->setTabEnabled(networkTabIndex, enabled);
    m_tabWidget->setTabEnabled(rulesTabIndex, enabled);
}

void ProgMainPage::onFilterSaved()
{
    if (isNetworkTabEnabled())
        return;

    // The driver doesn't check a blocked program's filters
    m_generalPage->selectAction(App::ActionAllow);
    m_rulesPage->setTerminatingBlock();

    selectTab(networkTabIndex);
}

void ProgMainPage::updatePendingConnsVisible()
{
    // Shown with the pending connections or their open window
    const bool visible = (m_pendingConnsCount > 0 || m_actPendingConns->isChecked());

    m_btPendingConns->setVisible(visible);
}

void ProgMainPage::updateServiceVisible()
{
    m_btService->setVisible(!svcHostServiceName().isEmpty());
}

QString ProgMainPage::svcHostServiceName() const
{
    if (!isSingleSelection() || isNew())
        return {};

    if (isWildcard() || app().isWildcard)
        return {};

    QString serviceName;
    FileUtil::isSvcHostService(app().appOriginPath, serviceName);

    return serviceName;
}

ProgBasePage *ProgMainPage::currentPage() const
{
    return pageAt(m_tabWidget->currentIndex());
}

ProgBasePage *ProgMainPage::pageAt(int index) const
{
    return m_pages.at(index);
}
