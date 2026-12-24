#ifndef PUBLISHEREDITDIALOG_H
#define PUBLISHEREDITDIALOG_H

#include <QDialog>

#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QPushButton)
QT_FORWARD_DECLARE_CLASS(QStringListModel)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class ListView;
class PublishersController;

class PublisherEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PublisherEditDialog(PublishersController *ctrl, QWidget *parent = nullptr);

    PublishersController *ctrl() const { return m_ctrl; }

    void initialize(const Publisher &publisher);

protected slots:
    void retranslateUi();

private:
    void setupController();

    void setupUi();
    QLayout *setupMainLayout();
    QLayout *setupNameLayout();
    QLayout *setupRootsLayout();
    QLayout *setupButtons();

    void updateRemoveRoot();
    void removeCurrentRoot();

    bool save();

private:
    PublishersController *m_ctrl = nullptr;

    QLabel *m_labelName = nullptr;
    QLabel *m_publisherName = nullptr;
    QLabel *m_labelRoots = nullptr;
    QToolButton *m_btRemoveRoot = nullptr;
    ListView *m_rootsView = nullptr;
    QLabel *m_labelHint = nullptr;
    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    QStringListModel *m_rootsModel = nullptr;

    QStringList m_removedRoots;

    Publisher m_publisher; // without the removed roots
};

#endif // PUBLISHEREDITDIALOG_H
