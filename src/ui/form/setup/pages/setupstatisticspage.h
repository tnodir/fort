#ifndef SETUPSTATISTICSPAGE_H
#define SETUPSTATISTICSPAGE_H

#include "setupbasepage.h"

class SetupStatisticsPage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupStatisticsPage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/chart_bar.png"; }
    QString title() const override;

protected:
    QString summaryText() const override;
    QString descriptionText() const override;
    QStringList hintTexts() const override;

protected slots:
    void onAboutToSave() override;

    void onRetranslateUi() override;

private:
    void setupUi();

    void saveLogFlags();
    void saveHistEnabled();

private:
    QCheckBox *m_cbLogStat = nullptr;
    QCheckBox *m_cbLogBlockedConn = nullptr;
    QCheckBox *m_cbHistEnabled = nullptr;
};

#endif // SETUPSTATISTICSPAGE_H
