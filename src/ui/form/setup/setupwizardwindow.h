#ifndef SETUPWIZARDWINDOW_H
#define SETUPWIZARDWINDOW_H

#include <form/controls/formwindow.h>

QT_FORWARD_DECLARE_CLASS(QStackedWidget)

class SetupBasePage;
class SetupWizardController;

class SetupWizardWindow : public FormWindow
{
    Q_OBJECT

public:
    explicit SetupWizardWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowSetupWizard; }
    QString windowIconPath() const override { return ":/icons/wand.png"; }
    QString helpSection() const override { return "setup-wizard"; }
    QString iniGroup() const override;

    SetupWizardController *ctrl() const { return m_ctrl; }

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    void onWindowClosed() override;

protected:
    void changeEvent(QEvent *event) override;

private:
    void setupController();

    void retranslateUi();

    void setupUi();
    void setupPages();
    QLayout *setupCategoriesLayout();
    QLayout *setupButtonsLayout();

    void updateCategoriesWidth();

    int currentPageIndex() const;
    void setCurrentPageIndex(int index);

    void updateButtons();

private:
    SetupWizardController *m_ctrl = nullptr;

    QStackedWidget *m_stackedPages = nullptr;

    QButtonGroup *m_btgCategories = nullptr;

    QPushButton *m_btBack = nullptr;
    QPushButton *m_btNext = nullptr;
    QPushButton *m_btFinish = nullptr;
    QPushButton *m_btCancel = nullptr;

    QList<SetupBasePage *> m_pages;
};

#endif // SETUPWIZARDWINDOW_H
