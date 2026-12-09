#include "tabbarclosebuttons.h"

#include <QEvent>
#include <QPainter>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>

#include "controlutil.h"

namespace {

inline constexpr char closeButtonName[] = "btTabClose";

bool isCloseButton(const QObject *o)
{
    return o->objectName() == closeButtonName;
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
QIcon tabCloseIcon(const QSize &size)
{
    constexpr qreal disabledOpacity = 0.3;

    QIcon icon = ControlUtil::closeIcon();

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

TabBarCloseButtons::TabBarCloseButtons(QTabBar *tabBar) : QObject(tabBar)
{
    tabBar->installEventFilter(this);

    // Qt adds its close buttons to the tabs: they are replaced
    tabBar->setTabsClosable(true);

    connect(tabBar, &QTabBar::currentChanged, this, &TabBarCloseButtons::updateButtons);
}

bool TabBarCloseButtons::eventFilter(QObject *watched, QEvent *event)
{
    // Qt's close button is added in the tab's insertion, before it's set as the tab's button
    if (event->type() == QEvent::ChildAdded
            && !isCloseButton(static_cast<QChildEvent *>(event)->child())) {
        scheduleUpdateButtons();
    }

    return QObject::eventFilter(watched, event);
}

QTabBar *TabBarCloseButtons::tabBar() const
{
    return static_cast<QTabBar *>(parent());
}

void TabBarCloseButtons::scheduleUpdateButtons()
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

void TabBarCloseButtons::updateButtons()
{
    const auto tabBar = this->tabBar();
    const auto side = closeSide(tabBar);
    const int currentIndex = tabBar->currentIndex();

    const int n = tabBar->count();
    for (int i = 0; i < n; ++i) {
        QWidget *button = tabBar->tabButton(i, side);
        if (!button)
            continue;

        if (!isCloseButton(button)) {
            QWidget *qtButton = button;

            button = createButton(qtButton);
            tabBar->setTabButton(i, side, button);

            // The replaced button is only hidden
            qtButton->deleteLater();
        }

        setButtonActive(button, i == currentIndex);
    }
}

QToolButton *TabBarCloseButtons::createButton(const QWidget *qtButton)
{
    const QSize size = qtButton->size();

    if (m_closeIcon.isNull()) {
        m_closeIcon = tabCloseIcon(size);
    }

    auto c = ControlUtil::createIconToolButton(QString());
    c->setObjectName(closeButtonName);
    c->setFocusPolicy(Qt::NoFocus);
    c->setToolTip(qtButton->toolTip());
    c->setIcon(m_closeIcon);
    c->setFixedSize(size);
    c->setIconSize(size);

    // Only the current tab's button is clickable
    connect(c, &QToolButton::clicked, this, [this] {
        const auto tabBar = this->tabBar();

        emit tabBar->tabCloseRequested(tabBar->currentIndex());
    });

    return c;
}
