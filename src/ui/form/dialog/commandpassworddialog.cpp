#include "commandpassworddialog.h"

#include <QLabel>

#include <form/controls/controlutil.h>
#include <form/controls/plaintextedit.h>

CommandPasswordDialog::CommandPasswordDialog(const QString &commandText, QWidget *parent) :
    PasswordDialog(parent)
{
    setupUi();
    retranslateUi();

    m_editCommand->setText(commandText);
}

void CommandPasswordDialog::retranslateUi()
{
    m_labelCommand->setText(tr("Allow this command from the command line?"));

    this->setWindowTitle(tr("Command confirmation"));
}

void CommandPasswordDialog::setupUi()
{
    hideUnlocking();

    m_labelCommand = ControlUtil::createLabel();

    // Command
    setupEditCommand();

    mainLayout()->insertWidget(0, m_labelCommand);
    mainLayout()->insertWidget(1, m_editCommand, 1);

    this->resize(560, 260);
}

void CommandPasswordDialog::setupEditCommand()
{
    m_editCommand = new PlainTextEdit();
    m_editCommand->setObjectName("editCommand");
    m_editCommand->setReadOnly(true);
    m_editCommand->setLayoutDirection(Qt::LeftToRight);
    m_editCommand->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
}
