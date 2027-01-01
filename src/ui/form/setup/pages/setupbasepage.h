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
    // Shown in bold above the description
    virtual QString summaryText() const = 0;
    virtual QString descriptionText() const = 0;

    // The explanations of the hint labels, in the order of their creation
    virtual QStringList hintTexts() const = 0;

    // The summary, the description and the content under them
    void setupPageLayout(QLayout *content);

    // The widget with its explanation under it. The title is the widget's part to highlight,
    // the whole widget by default
    void addWidgetWithHint(QBoxLayout *layout, QWidget *widget, QWidget *title = nullptr);

    // The control with its label as the title. Returns the row's widget
    QWidget *addRowWithHint(QBoxLayout *layout, QLabel *label, QWidget *control);

    void changeEvent(QEvent *event) override;

protected slots:
    void onRetranslateUi() override;

private:
    QLabel *createHintLabel();

    // Smaller than the page's font
    void updateHintFonts();

private:
    QLabel *m_labelSummary = nullptr;
    QLabel *m_labelDescription = nullptr;
    QList<QLabel *> m_hintLabels;
};

#endif // SETUPBASEPAGE_H
