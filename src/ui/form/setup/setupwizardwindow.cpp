#include "setupwizardwindow.h"

#include <QButtonGroup>
#include <QEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/guiutil.h>

#include "pages/setupdnspage.h"
#include "pages/setupfilecheckspage.h"
#include "pages/setupfiltermodepage.h"
#include "pages/setupschedulepage.h"
#include "pages/setupservicespage.h"
#include "pages/setupstatisticspage.h"
#include "setupwizardcontroller.h"

using namespace Fort;

namespace {

QFont categoryFont(bool isCurrent)
{
    return isCurrent ? GuiUtil::fontBold() : QFont();
}

}

SetupWizardWindow::SetupWizardWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new SetupWizardController(this))
{
    setupUi();
    setupController();

    setupFormWindow();
}

QString SetupWizardWindow::iniGroup() const
{
    return IniUser::setupWizardWindowGroup();
}

void SetupWizardWindow::saveWindowState(bool /*wasVisible*/)
{
    saveIniWindowGeometry();

    confManager()->saveIniUser();
}

void SetupWizardWindow::restoreWindowState()
{
    restoreIniWindowGeometry(QSize(760, 600));
}

void SetupWizardWindow::onWindowClosed()
{
    ctrl()->saveWizardShown();
}

void SetupWizardWindow::changeEvent(QEvent *event)
{
    FormWindow::changeEvent(event);

    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
        // The buttons may get the change after the window
        QMetaObject::invokeMethod(
                this, &SetupWizardWindow::updateCategoriesWidth, Qt::QueuedConnection);
        break;
    default:
        break;
    }
}

void SetupWizardWindow::setupController()
{
    connect(ctrl(), &SetupWizardController::retranslateUi, this, &SetupWizardWindow::retranslateUi);

    emit ctrl()->retranslateUi();
}

void SetupWizardWindow::retranslateUi()
{
    this->unsetLocale();

    for (int i = 0; i < m_pages.size(); ++i) {
        // The space widens the icon's gap, fixed in the styles
        m_btgCategories->button(i)->setText(' ' + m_pages.at(i)->title());
    }
    updateCategoriesWidth();

    m_btBack->setText(tr("Back"));
    m_btNext->setText(tr("Next"));
    m_btFinish->setText(tr("Finish"));
    m_btCancel->setText(tr("Cancel"));

    this->setWindowTitle(tr("Setup Wizard"));
}

void SetupWizardWindow::setupUi()
{
    // Pages
    setupPages();

    // Categories
    auto categoriesLayout = setupCategoriesLayout();

    auto pagesLayout = new QHBoxLayout();
    pagesLayout->addLayout(categoriesLayout);
    pagesLayout->addWidget(ControlUtil::createVSeparator());
    pagesLayout->addWidget(m_stackedPages, 1);

    // Dialog buttons
    auto buttonsLayout = setupButtonsLayout();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addLayout(pagesLayout, 1);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);

    this->setLayout(layout);

    setCurrentPageIndex(0);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(600, 400);
}

void SetupWizardWindow::setupPages()
{
    auto dnsPage = new SetupDnsPage(ctrl());
    auto schedulePage = new SetupSchedulePage(ctrl());

    connect(dnsPage, &SetupDnsPage::blocklistChecked, schedulePage,
            &SetupSchedulePage::enableZoneDownloader);

    m_pages = {
        new SetupFilterModePage(ctrl()),
        new SetupServicesPage(ctrl()),
        new SetupFileChecksPage(ctrl()),
        dnsPage,
        new SetupStatisticsPage(ctrl()),
        schedulePage,
    };

    m_stackedPages = new QStackedWidget();
    m_stackedPages->setObjectName("stackedPages");

    for (SetupBasePage *page : std::as_const(m_pages)) {
        m_stackedPages->addWidget(ControlUtil::wrapToScrollArea(page));
    }
}

QLayout *SetupWizardWindow::setupCategoriesLayout()
{
    m_btgCategories = new QButtonGroup(this);
    m_btgCategories->setExclusive(true);

    auto layout = ControlUtil::createVLayout();

    for (int i = 0; i < m_pages.size(); ++i) {
        auto button = ControlUtil::createFlatToolButton(m_pages.at(i)->iconPath());
        button->setObjectName(QString("btCategory%1").arg(i));
        button->setCheckable(true);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        m_btgCategories->addButton(button, i);

        layout->addWidget(button);
    }

    layout->addStretch();

    connect(m_btgCategories, &QButtonGroup::idClicked, this,
            &SetupWizardWindow::setCurrentPageIndex);
    connect(m_btgCategories, &QButtonGroup::buttonToggled, this,
            [](QAbstractButton *button, bool checked) { button->setFont(categoryFont(checked)); });

    return layout;
}

QLayout *SetupWizardWindow::setupButtonsLayout()
{
    m_btBack = new QPushButton();
    m_btBack->setObjectName("btBack");
    m_btNext = new QPushButton();
    m_btNext->setObjectName("btNext");
    m_btFinish = new QPushButton();
    m_btFinish->setObjectName("btFinish");
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");

    connect(m_btBack, &QAbstractButton::clicked, this,
            [&] { setCurrentPageIndex(currentPageIndex() - 1); });
    connect(m_btNext, &QAbstractButton::clicked, this,
            [&] { setCurrentPageIndex(currentPageIndex() + 1); });
    connect(m_btFinish, &QAbstractButton::clicked, ctrl(), &SetupWizardController::saveChanges);
    connect(m_btCancel, &QAbstractButton::clicked, ctrl(), &SetupWizardController::closeWindow);

    return ControlUtil::createHLayoutByWidgets(
            { /*stretch*/ nullptr, m_btBack, m_btNext, m_btFinish, m_btCancel }, /*margin=*/0);
}

void SetupWizardWindow::updateCategoriesWidth()
{
    const auto buttons = m_btgCategories->buttons();

    // The width doesn't depend on the current page
    for (QAbstractButton *button : buttons) {
        button->setFont(categoryFont(/*isCurrent=*/true));
        button->setMinimumWidth(button->sizeHint().width());
        button->setFont(categoryFont(button->isChecked()));
    }
}

int SetupWizardWindow::currentPageIndex() const
{
    return m_stackedPages->currentIndex();
}

void SetupWizardWindow::setCurrentPageIndex(int index)
{
    m_stackedPages->setCurrentIndex(index);
    m_btgCategories->button(index)->setChecked(true);

    updateButtons();
}

void SetupWizardWindow::updateButtons()
{
    const int index = currentPageIndex();
    const bool isLastPage = (index == m_pages.size() - 1);

    m_btBack->setEnabled(index > 0);
    m_btNext->setEnabled(!isLastPage);
    m_btFinish->setEnabled(isLastPage);
}
