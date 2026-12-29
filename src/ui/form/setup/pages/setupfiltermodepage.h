#ifndef SETUPFILTERMODEPAGE_H
#define SETUPFILTERMODEPAGE_H

#include "setupbasepage.h"

QT_FORWARD_DECLARE_CLASS(QButtonGroup)

class LabelSpinCombo;

class SetupFilterModePage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupFilterModePage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/fort.png"; }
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
    QLayout *setupModesLayout();
    void setupAutoLearnSeconds();

    void saveFilterMode();
    void saveAutoLearnSeconds();

private:
    bool m_autoLearnSecondsEdited = false;

    QButtonGroup *m_btgModes = nullptr;

    LabelSpinCombo *m_lscAutoLearnSeconds = nullptr;
};

#endif // SETUPFILTERMODEPAGE_H
