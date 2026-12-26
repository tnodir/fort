#ifndef BINDEDITDIALOG_H
#define BINDEDITDIALOG_H

#include <QDialog>

#include <conf/bind.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QComboBox)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QPushButton)

class BindsController;
class LineEdit;

class BindEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BindEditDialog(BindsController *ctrl, QWidget *parent = nullptr);

    BindsController *ctrl() const { return m_ctrl; }

    bool isEmpty() const { return m_bind.bindId == 0; }

    void initialize(const Bind &bind);

protected slots:
    void retranslateUi();

private:
    void setupController();

    void setupUi();
    QLayout *setupMainLayout();
    QLayout *setupFieldsLayout();
    QLayout *setupButtons();

    // The system's current interfaces and the bind's one, when it isn't connected
    void updateAdapters();

    // Focuses the invalid field
    bool checkField(Bind::Field field);

    bool save();

    void fillBind(Bind &bind) const;

private:
    BindsController *m_ctrl = nullptr;

    QLabel *m_labelName = nullptr;
    LineEdit *m_editName = nullptr;
    QLabel *m_labelAdapter = nullptr;
    QComboBox *m_comboAdapter = nullptr;
    QCheckBox *m_cbBindUdp = nullptr;
    QLabel *m_labelUdpHint = nullptr;
    QPushButton *m_btOk = nullptr;
    QPushButton *m_btCancel = nullptr;

    Bind m_bind;
};

#endif // BINDEDITDIALOG_H
