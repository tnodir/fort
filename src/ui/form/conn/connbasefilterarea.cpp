#include "connbasefilterarea.h"

#include <QCheckBox>
#include <QFrame>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <conf/app.h>
#include <form/controls/controlutil.h>
#include <form/controls/menuutil.h>
#include <util/iconutil.h>

#include "flagmenu.h"

ConnBaseFilterArea::ConnBaseFilterArea(QWidget *parent) : QWidget(parent) { }

void ConnBaseFilterArea::setApp(const App &app, const QString &appName)
{
    m_app = app.connApp();

    m_cbApp->setToolTip(app.appPath);
    checkRowBox(m_cbApp, appName);

    onFilterEdited();
}

ConnApp ConnBaseFilterArea::checkedApp() const
{
    return m_cbApp->isChecked() ? m_app : ConnApp();
}

void ConnBaseFilterArea::retranslateUi()
{
    m_btFilter->setToolTip(tr("Filters"));

    m_btClearFilter->setText(tr("Clear Filters"));

    m_directionMenu->retranslateDirectionMenu();
}

void ConnBaseFilterArea::setupFilterButton(
        const QList<QWidget *> &flagWidgets, const QList<QWidget *> &rowWidgets)
{
    // Hidden till a row is chosen
    m_rowSeparator = ControlUtil::createHSeparator();
    m_rowSeparator->setVisible(false);

    m_cbApp = createRowBox(":/icons/application.png", "cbApp");

    setupClearFilter();

    const QList<QWidget *> appWidgets = { m_rowSeparator, m_cbApp };

    auto layout = ControlUtil::createVLayoutByWidgets(
            flagWidgets + appWidgets + rowWidgets << ControlUtil::createHSeparator());
    layout->addWidget(m_btClearFilter, 0, Qt::AlignCenter);

    auto menu = MenuUtil::createMenuByLayout(layout, this);

    m_btFilter = ControlUtil::createButton(QString());
    m_btFilter->setObjectName("btFilter");
    m_btFilter->setMenu(menu);
}

void ConnBaseFilterArea::setupClearFilter()
{
    m_btClearFilter = ControlUtil::createFlatToolButton(":/icons/broom.png", [&] {
        resetMenuFilters();
        onFilterEdited();
    });
    m_btClearFilter->setObjectName("btClearFilter");
}

void ConnBaseFilterArea::setupDirectionMenu()
{
    m_directionMenu = FlagMenu::createDirectionMenu(this);

    connect(m_directionMenu, &FlagMenu::edited, this, &ConnBaseFilterArea::onFilterEdited);
}

QCheckBox *ConnBaseFilterArea::createRowBox(const QString &iconPath, const QString &objectName)
{
    auto cb = ControlUtil::createCheckBox(iconPath);
    cb->setObjectName(objectName);
    cb->setVisible(false);
    connect(cb, &QCheckBox::clicked, this, [&] { onFilterEdited(); });

    return cb;
}

void ConnBaseFilterArea::checkRowBox(QCheckBox *cb, const QString &text)
{
    cb->setText(text);
    cb->setChecked(true);
    cb->setVisible(true);
    m_rowSeparator->setVisible(true);
}

void ConnBaseFilterArea::onFilterEdited()
{
    if (updateFilter()) {
        updateFilterIcon();

        emit filterChanged();
    }
}

bool ConnBaseFilterArea::isMenuFiltered() const
{
    return m_cbApp->isChecked();
}

void ConnBaseFilterArea::resetMenuFilters()
{
    m_cbApp->setChecked(false);
}

void ConnBaseFilterArea::updateFilterIcon()
{
    m_btFilter->setIcon(IconUtil::filterIcon(isMenuFiltered()));
}
