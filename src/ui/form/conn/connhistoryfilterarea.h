#ifndef CONNHISTORYFILTERAREA_H
#define CONNHISTORYFILTERAREA_H

#include <model/connhistoryfilter.h>

#include "connbasefilterarea.h"

QT_FORWARD_DECLARE_CLASS(QComboBox)

class ConnHistoryFilterArea : public ConnBaseFilterArea
{
    Q_OBJECT

public:
    explicit ConnHistoryFilterArea(QWidget *parent = nullptr);

    // Without the search text
    const ConnHistoryFilter &filter() const { return m_filter; }

    // Not in the area's layout: the window places it beside the tabs
    QComboBox *comboPeriod() const { return m_comboPeriod; }

    void resetApp();

    void setHostName(const QString &hostName);
    void resetHostName();

    void setInbound(bool inbound);

    void setOnlyOpenedEnabled(bool v);

    void retranslateUi() override;

protected:
    bool updateFilter() override;

    bool isMenuFiltered() const override;
    void resetMenuFilters() override;

private:
    void setupUi();
    void setupOnlyOpened();
    void setupPeriod();

private:
    ConnHistoryFilter m_filter;

    QString m_hostName;

    QCheckBox *m_cbOnlyOpened = nullptr;
    QCheckBox *m_cbHost = nullptr;
    QComboBox *m_comboPeriod = nullptr;
};

#endif // CONNHISTORYFILTERAREA_H
