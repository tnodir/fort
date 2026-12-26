#ifndef BINDSWINDOW_H
#define BINDSWINDOW_H

#include <form/controls/listwindow.h>

class BindEditDialog;
class BindsController;

class BindsWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit BindsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowBinds; }
    QString windowIconPath() const override { return ":/icons/network_adapter.png"; }
    QString helpSection() const override { return "interfaces"; }
    QString iniGroup() const override;

    BindsController *ctrl() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

protected:
    int listMaxCount() const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

protected slots:
    void retranslateWindowTitle() override;

private:
    void setupTableBindsHeader();

private:
    BindEditDialog *m_formBindEdit = nullptr;
};

#endif // BINDSWINDOW_H
