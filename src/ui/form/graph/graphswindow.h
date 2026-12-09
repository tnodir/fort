#ifndef GRAPHSWINDOW_H
#define GRAPHSWINDOW_H

#include <form/controls/listwindow.h>

class GraphListModel;
class GraphsController;

class GraphsWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit GraphsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowGraphs; }
    QString windowIconPath() const override { return ":/icons/action_log.png"; }
    QString helpSection() const override { return "traffic-graph"; }
    QString iniGroup() const override;

    GraphsController *ctrl() const;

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
    void retranslateWindowTitle() override;

private:
    GraphListModel *graphListModel() const;

    void setupTableGraphsHeader();

    void openGraphEditForm(int graphId);
};

#endif // GRAPHSWINDOW_H
