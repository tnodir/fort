#ifndef STATISTICSPAGE_H
#define STATISTICSPAGE_H

#include "optbasepage.h"

class LabelSpinCombo;
class TimePeriodSelector;

class StatisticsPage : public OptBasePage
{
    Q_OBJECT

public:
    explicit StatisticsPage(OptionsController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "statistics-tab"; }

public slots:
    void onResetToDefault() override;

protected slots:
    void onAboutToSave() override;

    void onRetranslateUi() override;

private:
    void retranslateTrafKeepDayNames();
    void retranslateTrafKeepMonthNames();
    void retranslateQuotaNames();
    void retranslateConnKeepCountNames();
    void retranslateHistKeepNames();

    void setupUi();
    QLayout *setupColumn1();
    QLayout *setupColumn2();

    void setupTrafficBox();
    void setupLogStat();
    void setupLogStatFlags();
    void setupActivePeriod();
    void setupMonthStart();
    void setupTrafKeep();
    void setupQuota();
    void setupConnBox();
    void setupLogConn();
    void setupHistBox();
    void setupHist();
    void setupHistKeep();

private:
    QGroupBox *m_gbTraffic = nullptr;
    QGroupBox *m_gbConn = nullptr;
    QGroupBox *m_gbHist = nullptr;

    QCheckBox *m_cbLogStat = nullptr;
    QCheckBox *m_cbLogStatNoFilter = nullptr;
    QCheckBox *m_cbLogStatReinjected = nullptr;
    TimePeriodSelector *m_activePeriodSelector = nullptr;
    LabelSpinCombo *m_lscMonthStart = nullptr;
    LabelSpinCombo *m_lscTrafHourKeepDays = nullptr;
    LabelSpinCombo *m_lscTrafDayKeepDays = nullptr;
    LabelSpinCombo *m_lscTrafMonthKeepMonths = nullptr;
    LabelSpinCombo *m_lscQuotaDayMb = nullptr;
    LabelSpinCombo *m_lscQuotaMonthMb = nullptr;
    QCheckBox *m_cbQuotaBlockInternet = nullptr;
    QCheckBox *m_cbLogAllowedConn = nullptr;
    QCheckBox *m_cbLogBlockedConn = nullptr;
    QCheckBox *m_cbLogAlertedConn = nullptr;
    QCheckBox *m_cbClearConnOnExit = nullptr;
    LabelSpinCombo *m_lscConnKeepCount = nullptr;
    QCheckBox *m_cbHistEnabled = nullptr;
    QCheckBox *m_cbHistLocalNet = nullptr;
    LabelSpinCombo *m_lscHistConnKeepDays = nullptr;
    LabelSpinCombo *m_lscHistConnKeepCount = nullptr;
    LabelSpinCombo *m_lscHistTrafKeepDays = nullptr;
};

#endif // STATISTICSPAGE_H
