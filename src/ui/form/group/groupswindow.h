#ifndef GROUPSWINDOW_H
#define GROUPSWINDOW_H

#include <form/controls/listwindow.h>

class GroupEditDialog;
class GroupsController;

struct GroupRow;

class GroupsWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit GroupsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowGroups; }
    QString windowIconPath() const override { return ":/icons/application_double.png"; }
    QString helpSection() const override { return "groups"; }
    QString iniGroup() const override;

    GroupsController *ctrl() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    static GroupEditDialog *showGroupEditDialog(int groupId, QWidget *parent);

protected:
    int listMaxCount() const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

protected slots:
    void retranslateWindowTitle() override;

private:
    void setupTableGroupsHeader();

    void openGroupEditForm(const GroupRow &groupRow);

private:
    GroupEditDialog *m_formGroupEdit = nullptr;
};

#endif // GROUPSWINDOW_H
