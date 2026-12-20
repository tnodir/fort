#ifndef LISTWINDOW_H
#define LISTWINDOW_H

#include <form/controls/formwindow.h>

class BaseController;
class TableItemModel;
class TableView;

class ListWindow : public FormWindow
{
    Q_OBJECT

protected:
    explicit ListWindow(BaseController *ctrl, TableItemModel *listModel, QWidget *parent,
            Qt::WindowFlags f = {});

    BaseController *ctrl() const { return m_ctrl; }
    TableItemModel *listModel() const { return m_listModel; }

    QBoxLayout *headerLayout() const { return m_headerLayout; }
    TableView *listView() const { return m_listView; }

    int listCurrentIndex() const;

    void initialize();

    // Above the list
    void insertInfoWidget(QWidget *w);

    void saveListWindowState(const QString &headerName, int headerVersion);
    void restoreListWindowState(
            const QString &headerName, int headerVersion, const QSize &defaultSize);

    template<typename Dialog, typename Controller, typename Row>
    void openItemEditDialog(Dialog *&dialog, Controller *ctrl, const Row &row)
    {
        if (!dialog) {
            dialog = new Dialog(ctrl, this);
        }

        dialog->initialize(row);

        WidgetWindow::showWidget(dialog);
    }

    virtual int listMaxCount() const = 0;
    virtual bool isItemRemovable(int /*row*/) const { return true; }
    virtual QString removeConfirmText() const = 0;

    virtual void addNewItem() = 0;
    virtual void editItem(int row) = 0;
    virtual void deleteItem(int row) = 0;

    virtual void activateItem(int row) { editItem(row); }

protected slots:
    virtual void retranslateUi();
    virtual void retranslateWindowTitle() = 0;

private:
    void setupController();

    void setupUi();
    QLayout *setupHeader();
    void setupListView();
    void setupListViewChanged();
    void setupListModelChanged();

    void editSelectedItem();
    void deleteSelectedItem();

private:
    BaseController *m_ctrl = nullptr;
    TableItemModel *m_listModel = nullptr;

    QPushButton *m_btEdit = nullptr;
    QAction *m_actAdd = nullptr;
    QAction *m_actEdit = nullptr;
    QAction *m_actRemove = nullptr;
    QBoxLayout *m_headerLayout = nullptr;
    TableView *m_listView = nullptr;
};

#endif // LISTWINDOW_H
