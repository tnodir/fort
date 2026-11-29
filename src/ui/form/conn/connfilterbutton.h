#ifndef CONNFILTERBUTTON_H
#define CONNFILTERBUTTON_H

#include <form/controls/pushbutton.h>
#include <util/conf/connlistfilter.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class LabelSpinCombo;

class ConnFilterButton : public PushButton
{
    Q_OBJECT

public:
    explicit ConnFilterButton(QWidget *parent = nullptr);

    int connsLimit() const;

    const ConnListFilter &filter() const { return m_filter; }

    void retranslateUi();

signals:
    void connsLimitChanged(); // by the user's edits only
    void filterChanged(); // by the user's edits only

private:
    void setupUi();
    void setupConnsLimit();
    void setupCheckBoxes();
    void setupClearFilter();

    void onFilterEdited();
    void clearFilter();

    void updateIcon();

private:
    ConnListFilter m_filter;

    LabelSpinCombo *m_lscConnsLimit = nullptr;
    QCheckBox *m_cbBlocked = nullptr;
    QCheckBox *m_cbInbound = nullptr;
    QCheckBox *m_cbAlerted = nullptr;
    QCheckBox *m_cbTerminated = nullptr;
    QToolButton *m_btClearFilter = nullptr;
};

#endif // CONNFILTERBUTTON_H
