#ifndef COMMANDPASSWORDDIALOG_H
#define COMMANDPASSWORDDIALOG_H

#include "passworddialog.h"

class PlainTextEdit;

// Confirms the one command by the password
class CommandPasswordDialog : public PasswordDialog
{
    Q_OBJECT

public:
    explicit CommandPasswordDialog(const QString &commandText, QWidget *parent = nullptr);

private:
    void retranslateUi();

    void setupUi();
    void setupEditCommand();

private:
    QLabel *m_labelCommand = nullptr;
    PlainTextEdit *m_editCommand = nullptr;
};

#endif // COMMANDPASSWORDDIALOG_H
