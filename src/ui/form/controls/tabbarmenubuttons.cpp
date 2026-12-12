#include "tabbarmenubuttons.h"

#include <QEvent>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>

#include <util/iconcache.h>

#include "controlutil.h"

namespace {

inline constexpr char menuButtonName[] = "btTabMenu";

bool isMenuButton(const QObject *o)
{
    return o->objectName() == menuButtonName;
}

QTabBar::ButtonPosition closeSide(const QTabBar *tabBar)
{
    return QTabBar::ButtonPosition(
            tabBar->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, tabBar));
}

QSize closeButtonSize(const QTabBar *tabBar)
{
    const auto style = tabBar->style();

    return { style->pixelMetric(QStyle::PM_TabCloseIndicatorWidth, nullptr, tabBar),
        style->pixelMetric(QStyle::PM_TabCloseIndicatorHeight, nullptr, tabBar) };
}

void replaceTabButton(QTabBar *tabBar, int index, QTabBar::ButtonPosition side, QWidget *button)
{
    QWidget *oldButton = tabBar->tabButton(index, side);
    if (oldButton == button)
        return;

    tabBar->setTabButton(index, side, button);

    // The replaced button is only hidden
    if (oldButton) {
        oldButton->deleteLater();
    }
}

}

TabBarMenuButtons::TabBarMenuButtons(QTabBar *tabBar) : QObject(tabBar)
{
    tabBar->installEventFilter(this);

    // Qt adds its close buttons to the tabs: they are replaced
    tabBar->setTabsClosable(true);

    connect(tabBar, &QTabBar::currentChanged, this, &TabBarMenuButtons::updateButtons);
}

bool TabBarMenuButtons::eventFilter(QObject *watched, QEvent *event)
{
    // Qt's close button is added in the tab's insertion, before it's set as the tab's button
    if (event->type() == QEvent::ChildAdded
            && !isMenuButton(static_cast<QChildEvent *>(event)->child())) {
        scheduleUpdateButtons();
    }

    return QObject::eventFilter(watched, event);
}

QTabBar *TabBarMenuButtons::tabBar() const
{
    return static_cast<QTabBar *>(parent());
}

void TabBarMenuButtons::scheduleUpdateButtons()
{
    if (m_updateScheduled)
        return;

    m_updateScheduled = true;

    QMetaObject::invokeMethod(
            this,
            [this] {
                m_updateScheduled = false;
                updateButtons();
            },
            Qt::QueuedConnection);
}

void TabBarMenuButtons::updateButtons()
{
    const auto tabBar = this->tabBar();
    const auto side = closeSide(tabBar);
    const int currentIndex = tabBar->currentIndex();

    // Only the current tab has the button
    const int n = tabBar->count();
    for (int i = 0; i < n; ++i) {
        if (i != currentIndex) {
            replaceTabButton(tabBar, i, side, nullptr);
        }
    }

    if (currentIndex >= 0) {
        updateCurrentButton(currentIndex);
    }
}

void TabBarMenuButtons::updateCurrentButton(int index)
{
    const auto tabBar = this->tabBar();
    const auto side = closeSide(tabBar);

    const QWidget *button = tabBar->tabButton(index, side);
    if (button && isMenuButton(button))
        return;

    replaceTabButton(tabBar, index, side, createButton());
}

QToolButton *TabBarMenuButtons::createButton()
{
    const QSize size = closeButtonSize(tabBar());

    auto c = ControlUtil::createIconToolButton(":/icons/bullet_blue.png");
    c->setObjectName(menuButtonName);
    c->setFocusPolicy(Qt::NoFocus);
    c->setFixedSize(size);
    c->setIconSize(size);

    connect(c, &QToolButton::clicked, this, [=, this] {
        emit menuRequested(tabBar()->currentIndex(), c->mapToGlobal(c->rect().bottomLeft()));
    });

    return c;
}
