#ifndef MASKSELECTOR_H
#define MASKSELECTOR_H

#include <QWidget>

#include <form/form_types.h>

QT_FORWARD_DECLARE_CLASS(QAbstractItemModel)
QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class PushButton;

struct MaskSelectorItem
{
    int id = 0;
    QString text;
};

class MaskSelector : public QWidget
{
    Q_OBJECT

public:
    PushButton *menuButton() const { return m_btMenu; }

    /* The menu's button shows only the icon and the counts, without the List Window's one */
    void setupIconButton();

    bool isTristate() const { return m_isTristate; }
    void setIsTristate(bool isTristate) { m_isTristate = isTristate; }

    // The masks are without the zero item; their setters reset it too
    quint32 mask() const { return quint32(m_idMask >> 1); }
    void setMask(quint32 mask);

    quint32 uncheckedMask() const { return quint32(m_uncheckedIdMask >> 1); }
    void setUncheckedMask(quint32 uncheckedMask);

    virtual void retranslateUi();

signals:
    void maskChanged();

protected:
    explicit MaskSelector(QAbstractItemModel *listModel, WindowCode listWindowCode,
            const QString &iconPath, QWidget *parent = nullptr);

    void setMaxCount(int maxCount) { m_maxCount = maxCount; }

    void enableZeroItem();

    /* At the menu's end */
    void addClearButton();

    // The bits are the items' ids, the zero item's one too
    quint64 idMask() const { return m_idMask; }
    quint64 uncheckedIdMask() const { return m_uncheckedIdMask; }

    virtual QString titleText() const = 0;
    virtual QString zeroItemText() const { return {}; }
    virtual MaskSelectorItem itemAt(int row) const = 0;

    // The ids of the items the menu lists
    virtual quint32 listedMask() const { return quint32(-1); }

    void onIdRemoved(int id);

    // The base's constructor refreshes the menu without the variant's listedMask()
    void refreshMenu();

private:
    void retranslateMaskText();

    void setupUi(WindowCode listWindowCode, const QString &iconPath);
    void setupListModel();

    void resetMenu();
    void clearMenu();
    void createMenu();
    void addMenuItem(const MaskSelectorItem &item);
    void updateMenu();
    void updateMenuEnabled();

    void onCheckBoxClicked();
    void onClearClicked();

private:
    bool m_isTristate = false;
    bool m_hasZeroItem = false;
    bool m_isIconButton = false;

    int m_maxCount = 0;

    quint64 m_idMask = 0;
    quint64 m_uncheckedIdMask = 0;

    QAbstractItemModel *m_listModel = nullptr;

    QBoxLayout *m_menuLayout = nullptr;
    QBoxLayout *m_listLayout = nullptr;
    QMenu *m_menu = nullptr;
    PushButton *m_btMenu = nullptr;
    QToolButton *m_btClear = nullptr;
    QToolButton *m_btListWindow = nullptr;
};

#endif // MASKSELECTOR_H
