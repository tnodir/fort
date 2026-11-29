#ifndef CONNFILTERBUTTON_H
#define CONNFILTERBUTTON_H

#include <QList>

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
    QToolButton *m_btClearFilter = nullptr;

    QList<QCheckBox *> m_cbFilters; // by the filter flags' bits
};

#endif // CONNFILTERBUTTON_H
