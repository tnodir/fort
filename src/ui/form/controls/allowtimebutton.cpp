#include "allowtimebutton.h"

#include <QMenu>
#include <QStyleOptionButton>
#include <QStyleOptionToolButton>
#include <QStylePainter>

#include <array>

#include "menuutil.h"

namespace {

inline constexpr std::array allowSecondValues = { 10, 30, 60 * 1, 60 * 5, 60 * 10, 60 * 30,
    60 * 60 * 1, 60 * 60 * 3, 60 * 60 * 6 };

}

AllowTimeButton::AllowTimeButton(int minSeconds, QWidget *parent) : ToolButton(parent)
{
    setupUi(minSeconds);
}

void AllowTimeButton::retranslateUi(const QString &text, const QString &toolTip)
{
    this->setText(text);
    this->setToolTip(toolTip);

    const QStringList list = { tr("10 seconds"), tr("30 seconds"), tr("1 minute"), tr("5 minutes"),
        tr("10 minutes"), tr("30 minutes"), tr("1 hour"), tr("3 hours"), tr("6 hours") };

    MenuUtil::setActionTexts(menu()->actions(), list);
}

void AllowTimeButton::paintEvent(QPaintEvent *event)
{
    if (toolButtonStyle() != Qt::ToolButtonTextBesideIcon) {
        ToolButton::paintEvent(event);
        return;
    }

    // QToolButton aligns such a label to the left: draw it centered, as QPushButton does
    QStyleOptionToolButton opt;
    initStyleOption(&opt);

    QStyleOptionButton label;
    label.initFrom(this);
    label.state = opt.state;
    label.rect = style()->subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButton, this);
    label.icon = opt.icon;
    label.iconSize = opt.iconSize;
    label.text = opt.text;

    opt.icon = QIcon();
    opt.text.clear();

    QStylePainter painter(this);
    painter.drawComplexControl(QStyle::CC_ToolButton, opt);
    painter.drawControl(QStyle::CE_PushButtonLabel, label);
}

void AllowTimeButton::setupUi(int minSeconds)
{
    auto menu = MenuUtil::createMenu(this);

    for (const int seconds : allowSecondValues) {
        auto a = menu->addAction(QString());
        a->setData(seconds);
        a->setVisible(seconds >= minSeconds);
    }

    this->setPopupMode(QToolButton::MenuButtonPopup);
    this->setMenu(menu);

    connect(this, &QToolButton::clicked, this, [&] { emit allowRequested(/*seconds=*/0); });
    connect(menu, &QMenu::triggered, this,
            [&](QAction *a) { emit allowRequested(a->data().toUInt()); });
}
