#ifndef SCENARIOSWINDOW_H
#define SCENARIOSWINDOW_H

#include <form/controls/listwindow.h>

class ScenarioEditDialog;
class ScenariosController;

class ScenariosWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit ScenariosWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowScenarios; }
    QString windowIconPath() const override { return ":/icons/luggage_brown.png"; }
    QString helpSection() const override { return "scenarios"; }
    QString iniGroup() const override;

    ScenariosController *ctrl() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

protected:
    int listMaxCount() const override;
    bool isItemRemovable(int row) const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

protected slots:
    void retranslateUi() override;
    void retranslateWindowTitle() override;

private:
    void setupEditMenu();
    void setupTableScenariosHeader();

    // 0: no Scenario at the row
    quint8 scenarioIdAt(int row) const;

    void switchToSelectedScenario();
    void updateSwitchAction();

private:
    QAction *m_actSwitch = nullptr;

    ScenarioEditDialog *m_formScenarioEdit = nullptr;
};

#endif // SCENARIOSWINDOW_H
