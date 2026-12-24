#ifndef PUBLISHERSWINDOW_H
#define PUBLISHERSWINDOW_H

#include <appinfo/appinfo.h>
#include <form/controls/listwindow.h>

class AppPathChecker;
class Publisher;
class PublisherEditDialog;
class PublisherListModel;
class PublishersController;

class PublishersWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit PublishersWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowPublishers; }
    QString windowIconPath() const override { return ":/icons/key.png"; }
    QString helpSection() const override { return "publishers"; }
    QString iniGroup() const override;

    PublishersController *ctrl() const;
    PublisherListModel *publisherListModel() const;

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
    void setupController();
    void setupPathChecker();
    void setupTablePublishersHeader();

    void onPathChecked();
    void checkSelectedFile();
    void showSignError(AppInfo::SignStatus signStatus);
    void trustFilePublisher(const Publisher &filePublisher);

private:
    AppPathChecker *m_pathChecker = nullptr; // its file waits for the signature's check

    PublisherEditDialog *m_formPublisherEdit = nullptr;
};

#endif // PUBLISHERSWINDOW_H
