#include "controlutil.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QFormLayout>
#include <QGraphicsOpacityEffect>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QToolButton>
#include <QWidgetAction>

#include <util/iconcache.h>
#include <util/iconutil.h>
#include <util/osutil.h>

#include "combobox.h"
#include "focusablemenu.h"
#include "labelcolor.h"
#include "labeldoublespin.h"
#include "labelspin.h"
#include "labelspincombo.h"
#include "lineedit.h"
#include "menubutton.h"
#include "menuwidget.h"
#include "optionsbutton.h"
#include "pushbutton.h"
#include "sidebutton.h"
#include "spinbox.h"
#include "statisticsbutton.h"
#include "toolbutton.h"

namespace {

void setupSpinBox(QSpinBox *spinBox, const ControlUtil::SpinValue &v, const QString &suffix,
        const std::function<void(int)> &onValueChanged)
{
    spinBox->setRange(v.min, v.max);
    spinBox->setSuffix(suffix);
    spinBox->setValue(v.value);

    QObject::connect(spinBox, QOverload<int>::of(&QSpinBox::valueChanged), onValueChanged);
}

inline constexpr int opacityAnimationDuration = 160; // as the line edits' Clear button

// The animation leads to the full transparency
bool isFadeOut(QPropertyAnimation *anim)
{
    return qFuzzyIsNull(anim->endValue().toReal());
}

// The widget's opacity effect and its animation are created once
QPropertyAnimation *opacityAnimation(QWidget *w)
{
    auto effect = qobject_cast<QGraphicsOpacityEffect *>(w->graphicsEffect());
    if (effect) {
        return effect->findChild<QPropertyAnimation *>();
    }

    effect = new QGraphicsOpacityEffect();
    w->setGraphicsEffect(effect);

    auto anim = new QPropertyAnimation(effect, "opacity", effect);
    anim->setDuration(opacityAnimationDuration);

    QObject::connect(anim, &QPropertyAnimation::finished, w, [=] {
        if (isFadeOut(anim)) {
            w->hide();
        }
    });

    return anim;
}

// The visibility, which the running animation leads to
bool isVisibleTarget(QWidget *w, QPropertyAnimation *anim)
{
    if (anim->state() == QAbstractAnimation::Running) {
        return !isFadeOut(anim);
    }

    return !w->isHidden();
}

void updateMenuToolTip(QMenu *menu)
{
    const auto a = menu->defaultAction();
    if (!a)
        return;

    menu->menuAction()->setToolTip(menu->title() + ": " + a->toolTip());
}

}

QCheckBox *ControlUtil::createCheckBox(const QString &iconPath)
{
    auto c = new QCheckBox();

    if (!iconPath.isEmpty()) {
        c->setIcon(IconCache::icon(iconPath));
    }

    return c;
}

QCheckBox *ControlUtil::createCheckBox(
        bool checked, const std::function<void(bool checked)> &onToggled)
{
    auto c = new QCheckBox();
    c->setChecked(checked);

    c->connect(c, &QCheckBox::toggled, onToggled);

    return c;
}

QCheckBox *ControlUtil::createCheckStateBox(
        const QString &iconPath, Qt::CheckState state, const std::function<void()> &onClicked)
{
    auto c = new QCheckBox();
    c->setIcon(IconCache::icon(iconPath));

    c->setTristate(true);
    c->setCheckState(state);

    c->connect(c, &QCheckBox::clicked, c, onClicked);

    return c;
}

QSpinBox *ControlUtil::createSpinBox()
{
    auto c = new SpinBox();
    return c;
}

QComboBox *ControlUtil::createComboBox(const QStringList &texts)
{
    auto c = new ComboBox();
    c->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    c->addItems(texts);
    return c;
}

QComboBox *ControlUtil::createComboBox(
        const QStringList &texts, const std::function<void(int index)> &onActivated)
{
    auto c = createComboBox(texts);

    c->connect(c, QOverload<int>::of(&QComboBox::activated), onActivated);

    return c;
}

void ControlUtil::activateComboBox(QComboBox *c, int index)
{
    c->setCurrentIndex(index);

    emit c->activated(index);
}

void ControlUtil::setComboBoxTexts(QComboBox *c, const QStringList &texts, int currentIndex)
{
    if (currentIndex < -1) {
        currentIndex = c->currentIndex();
    }

    currentIndex = qBound(-1, currentIndex, texts.size() - 1);

    c->clear();
    c->addItems(texts);

    for (int i = 0; i < texts.size(); ++i) {
        c->setItemData(i, texts[i], Qt::ToolTipRole);
    }

    c->setCurrentIndex(currentIndex);
}

void ControlUtil::setComboBoxIcons(QComboBox *c, const QStringList &iconPaths)
{
    int index = 0;
    for (const QString &iconPath : iconPaths) {
        c->setItemIcon(index, IconCache::icon(iconPath));

        ++index;
    }
}

void ControlUtil::setComboBoxItemsEnabled(QComboBox *c, bool enabled, int fromIndex, int toIndex)
{
    auto comboModel = qobject_cast<QStandardItemModel *>(c->model());
    Q_ASSERT(comboModel);

    if (toIndex == -1) {
        toIndex = fromIndex;
    }

    for (int i = fromIndex; i <= toIndex; ++i) {
        auto item = comboModel->item(i);
        Q_ASSERT(item);

        item->setEnabled(enabled);
    }
}

void ControlUtil::selectComboBoxData(QComboBox *c, const QVariant &data)
{
    const int index = c->findData(data);

    c->setCurrentIndex(index < 0 ? 0 : index);
}

void ControlUtil::refillComboBoxes(
        const QList<QComboBox *> &comboBoxes, const std::function<void()> &fill)
{
    QVariantList dataList;
    dataList.reserve(comboBoxes.size());

    for (QComboBox *c : comboBoxes) {
        dataList.append(c->currentData());
        c->clear();
    }

    fill();

    for (int i = 0; i < comboBoxes.size(); ++i) {
        selectComboBoxData(comboBoxes[i], dataList[i]);
    }
}

QPushButton *ControlUtil::createButton(const QString &iconPath, const QString &text)
{
    auto c = new PushButton(IconCache::icon(iconPath), text);

    return c;
}

QPushButton *ControlUtil::createButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = new PushButton(IconCache::icon(iconPath), QString());

    c->connect(c, &QPushButton::clicked, onClicked);

    return c;
}

QToolButton *ControlUtil::createSideButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = new SideButton();
    c->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    c->setAutoRaise(true);
    c->setAutoExclusive(true);
    c->setCheckable(true);

    c->setIcon(IconCache::icon(iconPath));

    c->setIconSize(QSize(24, 24));
    c->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);

    c->connect(c, &QToolButton::clicked, onClicked);

    return c;
}

QToolButton *ControlUtil::createToolButton(const QString &iconPath)
{
    auto c = new ToolButton();
    c->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    c->setIcon(IconCache::icon(iconPath));
    return c;
}

QToolButton *ControlUtil::createToolButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = createToolButton(iconPath);

    c->connect(c, &QToolButton::clicked, onClicked);

    return c;
}

void ControlUtil::setToolButtonFlat(QToolButton *c)
{
    c->setCursor(Qt::PointingHandCursor);
    c->setAutoRaise(true);
    c->setFocusPolicy(Qt::TabFocus);
}

QToolButton *ControlUtil::createFlatToolButton(const QString &iconPath)
{
    auto c = createToolButton(iconPath);
    c->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    setToolButtonFlat(c);
    return c;
}

QToolButton *ControlUtil::createFlatToolButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = createFlatToolButton(iconPath);

    c->connect(c, &QToolButton::clicked, onClicked);

    return c;
}

QToolButton *ControlUtil::createIconToolButton(const QString &iconPath)
{
    auto c = createFlatToolButton(iconPath);
    c->setToolButtonStyle(Qt::ToolButtonIconOnly);
    return c;
}

QToolButton *ControlUtil::createIconToolButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = createFlatToolButton(iconPath, onClicked);
    c->setToolButtonStyle(Qt::ToolButtonIconOnly);
    return c;
}

QToolButton *ControlUtil::createCheckableIconToolButton(
        const QString &iconPath, const QString &checkedIconPath)
{
    auto c = createIconToolButton(QString());
    c->setCheckable(true);
    c->setIcon(IconUtil::checkableIcon(iconPath, checkedIconPath));

    return c;
}

QToolButton *ControlUtil::createClearButton(const std::function<void()> &onClicked)
{
    auto c = createIconToolButton(QString(), onClicked);
    c->setIcon(IconUtil::clearIcon());
    return c;
}

QToolButton *ControlUtil::createCloseButton(const std::function<void()> &onClicked)
{
    auto c = createIconToolButton(QString(), onClicked);
    c->setIcon(IconUtil::closeIcon());
    return c;
}

QToolButton *ControlUtil::createSplitterButton(
        const QString &iconPath, const std::function<void()> &onClicked)
{
    auto c = createFlatToolButton(iconPath, onClicked);
    c->setToolButtonStyle(Qt::ToolButtonIconOnly);
    c->setFixedSize(32, 32);
    return c;
}

QLabel *ControlUtil::createLabel(const QString &text)
{
    auto c = new QLabel(text);
    return c;
}

QLabel *ControlUtil::createIconLabel(const QSize &size)
{
    auto c = createLabel();
    c->setScaledContents(true);
    c->setFixedSize(size);
    return c;
}

QLabel *ControlUtil::createIconLabel(const QString &iconPath, const QSize &size)
{
    auto c = createIconLabel(size);
    c->setPixmap(IconCache::pixmap(iconPath, size));
    return c;
}

QLineEdit *ControlUtil::createLineLabel()
{
    auto c = new LineEdit();
    c->setReadOnly(true);
    c->setFrame(false);

    QPalette pal;
    pal.setColor(QPalette::Base, Qt::transparent);
    c->setPalette(pal);

    return c;
}

QLineEdit *ControlUtil::createLineEdit(
        const QString &text, const std::function<void(const QString &text)> &onEdited)
{
    auto c = new QLineEdit(text);

    c->connect(c, &QLineEdit::textChanged, onEdited);

    return c;
}

QLineEdit *ControlUtil::createSearchEdit(const std::function<void(const QString &text)> &onEdited)
{
    auto c = createLineEdit(QString(), onEdited);
    c->setObjectName("editSearch");
    c->setClearButtonEnabled(true);
    c->setMaxLength(200);
    c->setMinimumWidth(60);
    c->setMaximumWidth(200);

    return c;
}

void ControlUtil::setupFindAction(QAction *action, QLineEdit *editSearch)
{
    QObject::connect(action, &QAction::triggered, editSearch, [=] {
        editSearch->setFocus();
        editSearch->selectAll();
    });
}

QMenu *ControlUtil::createMenu(QWidget *parent)
{
    auto menu = new QMenu(parent);

    menu->setAttribute(Qt::WA_WindowPropagation); // to inherit default font

    return menu;
}

int ControlUtil::selectedActionIndex(QMenu *menu)
{
    return menu->actions().indexOf(menu->defaultAction());
}

void ControlUtil::selectMenuAction(QMenu *menu, int index)
{
    selectMenuAction(menu, menu->actions().at(index));
}

void ControlUtil::selectMenuAction(QMenu *menu, QAction *a)
{
    menu->setDefaultAction(a);

    menu->setIcon(a->icon());

    // A tool bar shows it on the menu's button
    updateMenuToolTip(menu);
}

void ControlUtil::setSelectMenuTexts(QMenu *menu, const QString &title, const QStringList &texts)
{
    menu->setTitle(title);

    setActionTexts(menu->actions(), texts);
    updateMenuToolTip(menu);
}

QToolButton *ControlUtil::createMenuToolButton(QMenu *menu)
{
    auto c = new QToolButton();
    setToolButtonFlat(c);

    c->setDefaultAction(menu->menuAction());

    // After setDefaultAction(), which sets the MenuButtonPopup mode
    c->setPopupMode(QToolButton::InstantPopup);

    return c;
}

namespace {

void addHeaderColumnActions(
        QMenu *menu, QHeaderView *header, const std::function<QString(int column)> &columnName)
{
    const int count = header->count();
    const bool canHide = (header->hiddenSectionCount() < count - 1);

    for (int i = 0; i < count; ++i) {
        const bool isHidden = header->isSectionHidden(i);

        auto a = menu->addAction(columnName(i));
        a->setCheckable(true);
        a->setChecked(!isHidden);
        a->setEnabled(isHidden || canHide);

        QObject::connect(a, &QAction::triggered, header,
                [=](bool checked) { header->setSectionHidden(i, !checked); });
    }
}

void addHeaderStretchAction(QMenu *menu, QHeaderView *header)
{
    auto a = menu->addAction(ControlUtil::tr("Stretch last column"));
    a->setCheckable(true);
    a->setChecked(header->stretchLastSection());

    QObject::connect(a, &QAction::triggered, header, &QHeaderView::setStretchLastSection);
}

bool canResizeHeaderSection(QHeaderView *header, int column)
{
    return column >= 0 && header->sectionResizeMode(column) != QHeaderView::Fixed;
}

void resizeHeaderSectionToContents(QHeaderView *header, int column)
{
    const auto view = qobject_cast<QAbstractItemView *>(header->parentWidget());
    const int size = qMax(view->sizeHintForColumn(column), header->sectionSizeHint(column));

    header->resizeSection(column, size);
}

void resizeAllHeaderSectionsToContents(QHeaderView *header)
{
    const int count = header->count();

    for (int i = 0; i < count; ++i) {
        if (header->isSectionHidden(i) || !canResizeHeaderSection(header, i))
            continue;

        resizeHeaderSectionToContents(header, i);
    }
}

void addHeaderResizeActions(QMenu *menu, QHeaderView *header, int column)
{
    auto a = menu->addAction(ControlUtil::tr("Resize column to contents"));
    a->setEnabled(canResizeHeaderSection(header, column));

    QObject::connect(
            a, &QAction::triggered, header, [=] { resizeHeaderSectionToContents(header, column); });

    auto aAll = menu->addAction(ControlUtil::tr("Resize all columns to contents"));

    QObject::connect(
            aAll, &QAction::triggered, header, [=] { resizeAllHeaderSectionsToContents(header); });
}

void showHeaderMenu(QHeaderView *header, const QPoint &pos,
        const std::function<QString(int column)> &columnName)
{
    auto menu = ControlUtil::createMenu();
    ControlUtil::deleteOnClose(menu);

    addHeaderResizeActions(menu, header, header->logicalIndexAt(pos));

    menu->addSeparator();

    addHeaderColumnActions(menu, header, columnName);

    menu->addSeparator();

    addHeaderStretchAction(menu, header);

    menu->popup(header->mapToGlobal(pos));
}

}

void ControlUtil::setupHeaderMenu(
        QHeaderView *header, const std::function<QString(int column)> &columnName)
{
    header->setContextMenuPolicy(Qt::CustomContextMenu);

    QObject::connect(header, &QHeaderView::customContextMenuRequested, header,
            [=](const QPoint &pos) { showHeaderMenu(header, pos, columnName); });
}

QMenu *ControlUtil::createMenuByLayout(QBoxLayout *layout, QWidget *parent)
{
    auto menu = new FocusableMenu(parent);
    auto wa = new QWidgetAction(menu);

    auto menuWidget = new MenuWidget(menu, wa);
    menuWidget->setLayout(layout);

    wa->setDefaultWidget(menuWidget);
    menu->addAction(wa);

    return menu;
}

QAction *ControlUtil::menuActionByData(QMenu *menu, const QVariant &data)
{
    const auto actions = menu->actions();

    for (QAction *a : actions) {
        if (a->data() == data)
            return a;
    }

    return nullptr;
}

void ControlUtil::setActionTexts(const QList<QAction *> &actions, const QStringList &texts)
{
    int index = 0;
    for (QAction *a : actions) {
        a->setText(texts.value(index));

        ++index;
    }
}

QBoxLayout *ControlUtil::createLayout(QBoxLayout::Direction direction, int margin)
{
    auto layout = new QBoxLayout(direction);

    if (margin >= 0) {
        layout->setContentsMargins(margin, margin, margin, margin);
    }

    return layout;
}

QLayout *ControlUtil::createRowLayout(QWidget *w1, QWidget *w2, int stretch1)
{
    auto layout = createHLayout();
    layout->addWidget(w1, stretch1);
    layout->addWidget(w2);
    return layout;
}

void ControlUtil::fillLayoutByWidgets(QBoxLayout *layout, const QList<QWidget *> &widgets)
{
    for (auto w : widgets) {
        if (!w) {
            layout->addStretch();
        } else {
            layout->addWidget(w);
        }
    }
}

QBoxLayout *ControlUtil::createLayoutByWidgets(
        const QList<QWidget *> &widgets, QBoxLayout::Direction direction, int margin)
{
    auto layout = createLayout(direction, margin);

    fillLayoutByWidgets(layout, widgets);

    return layout;
}

QFrame *ControlUtil::createSeparator(Qt::Orientation o)
{
    auto c = new QFrame();
    c->setFrameShape(o == Qt::Horizontal ? QFrame::HLine : QFrame::VLine);
    c->setFrameShadow(QFrame::Sunken);
    return c;
}

void ControlUtil::clearLayout(QLayout *layout)
{
    if (!layout)
        return;

    int i = layout->count();
    while (--i >= 0) {
        auto item = layout->takeAt(i);

        auto w = item->widget();
        if (w) {
            w->deleteLater();
        } else {
            clearLayout(item->layout());
        }

        delete item;
    }
}

QWidget *ControlUtil::wrapToWidget(QLayout *layout)
{
    auto widget = new QWidget();
    widget->setLayout(layout);

    return widget;
}

QLayout *ControlUtil::createScrollLayout(QLayout *content, bool isBgTransparent)
{
    auto contentWidget = wrapToWidget(content);

    auto scrollArea = wrapToScrollArea(contentWidget, isBgTransparent);

    auto layout = createHLayout();
    layout->addWidget(scrollArea);

    return layout;
}

QWidget *ControlUtil::wrapToScrollArea(QWidget *content, bool isBgTransparent)
{
    auto c = new QScrollArea();
    c->setContentsMargins(0, 0, 0, 0);
    c->setFrameShape(QFrame::NoFrame);
    c->setWidgetResizable(true);
    c->setWidget(content);

    if (isBgTransparent) {
        c->viewport()->setAutoFillBackground(false);
        content->setAutoFillBackground(false);
    }

    return c;
}

LabelSpinCombo *ControlUtil::createSpinCombo(const SpinValue &v, const QVector<int> &values,
        const QString &suffix, const std::function<void(int)> &onValueChanged)
{
    auto c = new LabelSpinCombo();
    c->setValues(values);

    setupSpinBox(c->spinBox(), v, suffix, onValueChanged);

    return c;
}

LabelSpin *ControlUtil::createSpin(
        const SpinValue &v, const QString &suffix, const std::function<void(int)> &onValueChanged)
{
    auto c = new LabelSpin();

    setupSpinBox(c->spinBox(), v, suffix, onValueChanged);

    return c;
}

LabelDoubleSpin *ControlUtil::createDoubleSpin(double v, double min, double max,
        const QString &suffix, const std::function<void(double)> &onValueChanged)
{
    auto c = new LabelDoubleSpin();

    auto spinBox = c->spinBox();
    spinBox->setRange(min, max);
    spinBox->setSuffix(suffix);
    spinBox->setValue(v);

    c->connect(c->spinBox(), QOverload<double>::of(&QDoubleSpinBox::valueChanged), onValueChanged);

    return c;
}

LabelColor *ControlUtil::createLabelColor(const QColor &color, const QColor &darkColor,
        const std::function<void(const QColor &color)> &onColorChanged,
        const std::function<void(const QColor &color)> &onDarkColorChanged)
{
    auto c = new LabelColor();
    c->setColor(color);
    c->setDarkColor(darkColor);

    c->connect(c, &LabelColor::colorChanged, onColorChanged);
    c->connect(c, &LabelColor::darkColorChanged, onDarkColorChanged);

    return c;
}

static QLabel *formRowLabelField(QWidget *field)
{
    auto label = qobject_cast<QLabel *>(field);
    Q_ASSERT(label);

    label->setMinimumWidth(70);

    return label;
}

QLabel *ControlUtil::formRowLabel(QFormLayout *formLayout, QWidget *field)
{
    return formRowLabelField(formLayout->labelForField(field));
}

QLabel *ControlUtil::formRowLabel(QFormLayout *formLayout, QLayout *field)
{
    return formRowLabelField(formLayout->labelForField(field));
}

void ControlUtil::setFormRowVisible(QLabel *label, bool visible)
{
    label->setVisible(visible);
    label->buddy()->setVisible(visible);
}

QPushButton *ControlUtil::createMenuButton()
{
    return new MenuButton();
}

QToolButton *ControlUtil::createOptionsButton(int tabIndex)
{
    return new OptionsButton(tabIndex);
}

QToolButton *ControlUtil::createStatisticsButton()
{
    return new StatisticsButton();
}

void ControlUtil::deleteOnClose(QWidget *w)
{
    w->setAttribute(Qt::WA_DeleteOnClose);
}

QAction *ControlUtil::setupHelpShortcut(QWidget *w, const QString &helpSection)
{
    return setupHelpShortcut(w, [=] { return helpSection; });
}

QAction *ControlUtil::setupHelpShortcut(QWidget *w, const std::function<QString()> &getHelpSection)
{
    auto a = new QAction(w);
    a->setShortcut(QKeySequence::HelpContents);

    QObject::connect(a, &QAction::triggered, w, [=] { OsUtil::openUserGuide(getHelpSection()); });

    w->addAction(a);

    return a;
}

void ControlUtil::setVisibleAnimated(QWidget *w, bool visible)
{
    auto anim = opacityAnimation(w);
    if (isVisibleTarget(w, anim) == visible)
        return;

    if (w->isHidden()) {
        static_cast<QGraphicsOpacityEffect *>(anim->targetObject())->setOpacity(0.0);
        w->show();
    }

    anim->stop();
    anim->setEndValue(visible ? 1.0 : 0.0);
    anim->start();

    // At once while the window is hidden
    if (!w->window()->isVisible()) {
        anim->setCurrentTime(anim->duration());
    }
}
