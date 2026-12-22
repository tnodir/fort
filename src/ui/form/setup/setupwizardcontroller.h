#ifndef SETUPWIZARDCONTROLLER_H
#define SETUPWIZARDCONTROLLER_H

#include <form/opt/optionscontroller.h>

class SetupWizardController : public OptionsController
{
    Q_OBJECT

public:
    explicit SetupWizardController(QObject *parent = nullptr);

    void saveWizardShown();

public slots:
    void closeWindow() override;

private:
    void refreshConfToEdit();
};

#endif // SETUPWIZARDCONTROLLER_H
