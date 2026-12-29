#ifndef SETUPSCHEDULEPAGE_H
#define SETUPSCHEDULEPAGE_H

#include "setupbasepage.h"

class SetupSchedulePage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupSchedulePage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/clock.png"; }
    QString title() const override;

    void enableZoneDownloader();

protected:
    QString summaryText() const override;
    QString descriptionText() const override;
    QStringList hintTexts() const override;

protected slots:
    void onAboutToSave() override;

    void onRetranslateUi() override;

private:
    void setupUi();

private:
    QList<QCheckBox *> m_cbTasks;
};

#endif // SETUPSCHEDULEPAGE_H
