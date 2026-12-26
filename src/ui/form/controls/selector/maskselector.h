#ifndef MASKSELECTOR_H
#define MASKSELECTOR_H

#include <QWidget>

#include <form/form_types.h>

QT_FORWARD_DECLARE_CLASS(QAbstractItemModel)
QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QCheckBox)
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

    void hideListWindowButton();

    bool isTristate() const { return m_isTristate; }
    void setIsTristate(bool isTristate);

    quint32 mask() const { return m_mask; }
    void setMask(quint32 mask);

    quint32 uncheckedMask() const { return m_uncheckedMask; }
    void setUncheckedMask(quint32 uncheckedMask);

    Qt::CheckState zeroItemState() const { return m_zeroItemState; }
    void setZeroItemState(Qt::CheckState state);

    virtual void retranslateUi();

signals:
    void maskChanged();

protected:
    explicit MaskSelector(QAbstractItemModel *listModel, WindowCode listWindowCode,
            const QString &iconPath, QWidget *parent = nullptr);

    void setMaxCount(int maxCount) { m_maxCount = maxCount; }

    void setZeroItemEnabled(bool enabled);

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
    void updateMenu();
    void updateMenuEnabled();

    void onCheckBoxClicked();
    void onZeroCheckBoxClicked();

private:
    bool m_isTristate = false;
    bool m_zeroItemEnabled = false;

    int m_maxCount = 0;

    Qt::CheckState m_zeroItemState = Qt::PartiallyChecked;

    quint32 m_mask = 0;
    quint32 m_uncheckedMask = 0;

    QAbstractItemModel *m_listModel = nullptr;

    QBoxLayout *m_menuLayout = nullptr;
    QBoxLayout *m_listLayout = nullptr;
    QCheckBox *m_cbZeroItem = nullptr;
    QMenu *m_menu = nullptr;
    PushButton *m_btMenu = nullptr;
    QToolButton *m_btListWindow = nullptr;
};

#endif // MASKSELECTOR_H
