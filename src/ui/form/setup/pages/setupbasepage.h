#ifndef SETUPBASEPAGE_H
#define SETUPBASEPAGE_H

#include <form/opt/pages/optbasepage.h>

QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QLayout)
QT_FORWARD_DECLARE_CLASS(QWidget)

/* The page's controls show the current options; onAboutToSave() writes the differences from the
 * saved ones: they may change while the Setup Wizard is open, e.g. the Auto-Learn ends */
class SetupBasePage : public OptBasePage
{
    Q_OBJECT

public:
    explicit SetupBasePage(OptionsController *ctrl, QWidget *parent = nullptr);

    virtual QString iconPath() const = 0;
    virtual QString title() const = 0;

protected:
    virtual QString descriptionText() const = 0;

    // The explanations of the hint labels, in the order of their creation
    virtual QStringList hintTexts() const = 0;

    // The description and the content under it
    void setupPageLayout(QLayout *content);

    // The widget with its explanation under it
    void addWidgetWithHint(QBoxLayout *layout, QWidget *widget);

protected slots:
    void onRetranslateUi() override;

private:
    QLabel *createHintLabel();

private:
    QLabel *m_labelDescription = nullptr;
    QList<QLabel *> m_hintLabels;
};

#endif // SETUPBASEPAGE_H
