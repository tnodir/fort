#ifndef GROUPSSELECTOR_H
#define GROUPSSELECTOR_H

#include <util/conf/groupfilter.h>

#include "maskselector.h"

struct GroupRow;

class GroupsSelector : public MaskSelector
{
    Q_OBJECT

public:
    explicit GroupsSelector(QWidget *parent = nullptr);

    /* The filter by the Groups: a flat button, the tristate items and No Group */
    void setupFilter();
    void resetFilter();

    GroupFilter groupFilter() const { return { idMask(), uncheckedIdMask() }; }

    void retranslateUi() override;

    // The text with the exclusive group's mark
    static QString groupText(const GroupRow &groupRow, const QString &text);

protected:
    QString titleText() const override;
    QString zeroItemText() const override;
    MaskSelectorItem itemAt(int row) const override;
};

#endif // GROUPSSELECTOR_H
