#ifndef CONTROLUTIL_H
#define CONTROLUTIL_H

#include <QBoxLayout>
#include <QObject>
#include <QVector>

#include <functional>

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QFormLayout)
QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QHeaderView)
QT_FORWARD_DECLARE_CLASS(QIcon)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QLayout)
QT_FORWARD_DECLARE_CLASS(QLineEdit)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QSpinBox)
QT_FORWARD_DECLARE_CLASS(QToolButton)
QT_FORWARD_DECLARE_CLASS(QVariant)

class LabelColor;
class LabelDoubleSpin;
class LabelSpin;
class LabelSpinCombo;

class ControlUtil
{
public:
    // A spin box's value and its range
    struct SpinValue
    {
        int value = 0;
        int min = 0;
        int max = 0;
    };

    static QCheckBox *createCheckBox(const QString &iconPath = {});
    static QCheckBox *createCheckBox(
            bool checked, const std::function<void(bool checked)> &onToggled);
    static QCheckBox *createCheckStateBox(
            const QString &iconPath, Qt::CheckState state, const std::function<void()> &onClicked);

    static QSpinBox *createSpinBox();

    static QComboBox *createComboBox(const QStringList &texts = {});
    static QComboBox *createComboBox(
            const QStringList &texts, const std::function<void(int index)> &onActivated);

    // Selects the index as the user does: calls the onActivated
    static void activateComboBox(QComboBox *c, int index);

    static void setComboBoxTexts(
            QComboBox *c, const QStringList &texts = {}, int currentIndex = -2);
    static void setComboBoxIcons(QComboBox *c, const QStringList &iconPaths);

    static void setComboBoxItemsEnabled(
            QComboBox *c, bool enabled, int fromIndex, int toIndex = -1);

    // Selects the item by its data, else the first item
    static void selectComboBoxData(QComboBox *c, const QVariant &data);

    // Clears the combo boxes, fills them and reselects their previous data
    static void refillComboBoxes(
            const QList<QComboBox *> &comboBoxes, const std::function<void()> &fill);

    static QPushButton *createButton(const QString &iconPath, const QString &text = QString());
    static QPushButton *createButton(
            const QString &iconPath, const std::function<void()> &onClicked);

    static QToolButton *createSideButton(
            const QString &iconPath, const std::function<void()> &onClicked);

    static QToolButton *createToolButton(const QString &iconPath);
    static QToolButton *createToolButton(
            const QString &iconPath, const std::function<void()> &onClicked);

    static void setToolButtonFlat(QToolButton *c);
    static QToolButton *createFlatToolButton(const QString &iconPath);
    static QToolButton *createFlatToolButton(
            const QString &iconPath, const std::function<void()> &onClicked);

    static QToolButton *createIconToolButton(const QString &iconPath);
    static QToolButton *createIconToolButton(
            const QString &iconPath, const std::function<void()> &onClicked);
    static QToolButton *createCheckableIconToolButton(
            const QString &iconPath, const QString &checkedIconPath);
    static QIcon checkableIcon(const QString &iconPath, const QString &checkedIconPath);
    static QIcon grayUncheckedIcon(const QString &iconPath, const QSize &size);

    // As the line edits' Clear button
    static QToolButton *createClearButton(const std::function<void()> &onClicked);
    static QIcon clearIcon();

    static QToolButton *createCloseButton(const std::function<void()> &onClicked);
    static QIcon closeIcon();

    static QToolButton *createSplitterButton(
            const QString &iconPath, const std::function<void()> &onClicked);

    static QLabel *createLabel(const QString &text = {});
    static QLabel *createIconLabel(const QSize &size);
    static QLabel *createIconLabel(const QString &iconPath, const QSize &size);
    static QLineEdit *createLineLabel();
    static QLineEdit *createLineEdit(
            const QString &text, const std::function<void(const QString &text)> &onChanged);
    static QLineEdit *createSearchEdit(const std::function<void(const QString &text)> &onChanged);

    // The Find action focuses the search field and selects its text
    static void setupFindAction(QAction *action, QLineEdit *editSearch);

    static QMenu *createMenu(QWidget *parent = nullptr);
    static QMenu *createMenuByLayout(QBoxLayout *layout, QWidget *parent);

    static QAction *menuActionByData(QMenu *menu, const QVariant &data);

    // A select menu's default action is its selected one, the menu's icon is of it, its tool tip is
    // "<title>: <action's tool tip>"
    static int selectedActionIndex(QMenu *menu);
    static void selectMenuAction(QMenu *menu, int index);
    static void selectMenuAction(QMenu *menu, QAction *a);
    static void setSelectMenuTexts(QMenu *menu, const QString &title, const QStringList &texts);
    static QToolButton *createMenuToolButton(QMenu *menu);

    // The header's context menu: the columns' visibility and the last section's stretch
    static void showHeaderMenu(QHeaderView *header, const QPoint &pos,
            const std::function<QString(int column)> &columnName, const QString &stretchLastText);

    static void setActionTexts(const QList<QAction *> &actions, const QStringList &texts);

    static QBoxLayout *createLayout(QBoxLayout::Direction direction, int margin = 0);
    inline static QBoxLayout *createHLayout(int margin = 0)
    {
        return createLayout(QBoxLayout::LeftToRight, margin);
    }
    inline static QBoxLayout *createVLayout(int margin = 0)
    {
        return createLayout(QBoxLayout::TopToBottom, margin);
    }

    static QLayout *createRowLayout(QWidget *w1, QWidget *w2, int stretch1 = 1);

    static void fillLayoutByWidgets(QBoxLayout *layout, const QList<QWidget *> &widgets);

    static QBoxLayout *createLayoutByWidgets(
            const QList<QWidget *> &widgets, QBoxLayout::Direction direction, int margin = -1);

    inline static QBoxLayout *createHLayoutByWidgets(
            const QList<QWidget *> &widgets, int margin = -1)
    {
        return createLayoutByWidgets(widgets, QBoxLayout::LeftToRight, margin);
    }
    inline static QBoxLayout *createVLayoutByWidgets(
            const QList<QWidget *> &widgets, int margin = -1)
    {
        return createLayoutByWidgets(widgets, QBoxLayout::TopToBottom, margin);
    }

    static QFrame *createSeparator(Qt::Orientation o = Qt::Horizontal);

    inline static QFrame *createHSeparator() { return createSeparator(Qt::Horizontal); }
    inline static QFrame *createVSeparator() { return createSeparator(Qt::Vertical); }

    static void clearLayout(QLayout *layout);

    static QWidget *wrapToWidget(QLayout *layout);

    static QLayout *createScrollLayout(QLayout *content, bool isBgTransparent = true);
    static QWidget *wrapToScrollArea(QWidget *content, bool isBgTransparent = true);

    static LabelSpinCombo *createSpinCombo(const SpinValue &v, const QVector<int> &values,
            const QString &suffix, const std::function<void(int value)> &onValueChanged);
    static LabelSpin *createSpin(const SpinValue &v, const QString &suffix,
            const std::function<void(int value)> &onValueChanged);
    static LabelDoubleSpin *createDoubleSpin(double v, double min, double max,
            const QString &suffix, const std::function<void(double value)> &onValueChanged);

    static LabelColor *createLabelColor(const QColor &color, const QColor &darkColor,
            const std::function<void(const QColor &color)> &onColorChanged,
            const std::function<void(const QColor &color)> &onDarkColorChanged);

    static QLabel *formRowLabel(QFormLayout *formLayout, QWidget *field);
    static QLabel *formRowLabel(QFormLayout *formLayout, QLayout *field);

    // The row added by its label's text and a field widget, the label's buddy
    static void setFormRowVisible(QLabel *label, bool visible);

    static QPushButton *createMenuButton();
    static QToolButton *createOptionsButton(int tabIndex = 0);
    static QToolButton *createStatisticsButton();

    static void deleteOnClose(QWidget *w);

    // F1 opens the User Guide's section
    static QAction *setupHelpShortcut(QWidget *w, const QString &helpSection);
    static QAction *setupHelpShortcut(QWidget *w, const std::function<QString()> &getHelpSection);

    // Fades in/out as the line edits' Clear button
    static void setVisibleAnimated(QWidget *w, bool visible);
};

#endif // CONTROLUTIL_H
