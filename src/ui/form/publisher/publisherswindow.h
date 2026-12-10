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
    explicit PublishersWindow(
            bool isSelect = false, QWidget *parent = nullptr, Qt::WindowFlags f = {});

    WindowCode windowCode() const override { return WindowPublishers; }
    QString windowIconPath() const override { return ":/icons/key.png"; }
    QString helpSection() const override { return "trusted-publishers"; }
    QString iniGroup() const override;

    bool isDockable() const override;

    PublishersController *ctrl() const;
    PublisherListModel *publisherListModel() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    // Selects the listed publisher
    bool selectPublisher(quint16 publisherId);

    // Selects the file's listed publisher, else asks to add it
    void addFilePublisher(const Publisher &filePublisher);

    static PublishersWindow *showPublishersDialog(bool isSelect, QWidget *parent);

signals:
    void publisherSelected(const Publisher &publisher);

protected:
    int listMaxCount() const override;
    bool isItemRemovable(int row) const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

    void activateItem(int row) override;

protected slots:
    void retranslateUi() override;
    void retranslateWindowTitle() override;

private:
    void setupController();
    void setupPathChecker();
    void setupTablePublishersHeader();
    void setupListModelReset();
    void setupSelectButtons();

    void emitPublisherSelected(int row);

    void onPathChecked();
    void checkSelectedFile();
    void showSignError(AppInfo::SignStatus signStatus);
    void trustFilePublisher(const Publisher &filePublisher);
    void confirmTrustPublisher(const Publisher &filePublisher, const QString &text);
    void trustPublisher(const Publisher &filePublisher);

private:
    bool m_isSelect = false; // opened to select a publisher

    quint16 m_resetPublisherId = 0; // to select on the list's reset

    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    AppPathChecker *m_pathChecker = nullptr; // its file waits for the signature's check

    PublisherEditDialog *m_formPublisherEdit = nullptr;
};

#endif // PUBLISHERSWINDOW_H
