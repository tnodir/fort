#include "tabbarmenubuttons.h"

#include <QEvent>
#include <QPainter>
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

void setButtonActive(QWidget *button, bool active)
{
    button->setEnabled(active);

    // A click on the inactive tab's button place selects the tab
    button->setAttribute(Qt::WA_TransparentForMouseEvents, !active);
}

// The inactive tab's button is more transparent than a disabled one
QIcon tabMenuIcon(const QSize &size)
{
    constexpr qreal disabledOpacity = 0.3;

    QIcon icon = IconCache::icon(":/icons/bullet_blue.png");

    const QPixmap grayPixmap = icon.pixmap(size, QIcon::Disabled);

    QPixmap pixmap(grayPixmap.size());
    pixmap.setDevicePixelRatio(grayPixmap.devicePixelRatio());
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setOpacity(disabledOpacity);
    p.drawPixmap(0, 0, grayPixmap);
    p.end();

    icon.addPixmap(pixmap, QIcon::Disabled);
    return icon;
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

    const int n = tabBar->count();
    for (int i = 0; i < n; ++i) {
        QWidget *button = tabBar->tabButton(i, side);
        if (!button)
            continue;

        if (!isMenuButton(button)) {
            QWidget *qtButton = button;

            button = createButton(qtButton->size());
            tabBar->setTabButton(i, side, button);

            // The replaced button is only hidden
            qtButton->deleteLater();
        }

        setButtonActive(button, i == currentIndex);
    }
}

QToolButton *TabBarMenuButtons::createButton(const QSize &size)
{
    if (m_menuIcon.isNull()) {
        m_menuIcon = tabMenuIcon(size);
    }

    auto c = ControlUtil::createIconToolButton(QString());
    c->setObjectName(menuButtonName);
    c->setFocusPolicy(Qt::NoFocus);
    c->setIcon(m_menuIcon);
    c->setFixedSize(size);
    c->setIconSize(size);

    // Only the current tab's button is clickable
    connect(c, &QToolButton::clicked, this, [=, this] {
        emit menuRequested(tabBar()->currentIndex(), c->mapToGlobal(c->rect().bottomLeft()));
    });

    return c;
}
