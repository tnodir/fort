#ifndef ALLOWPROCESSBUTTON_H
#define ALLOWPROCESSBUTTON_H

#include <form/controls/allowtimebutton.h>

// Allows the paused connections' process till its exit or for the menu's time
class AllowProcessButton : public AllowTimeButton
{
    Q_OBJECT

public:
    explicit AllowProcessButton(QWidget *parent = nullptr);

    void retranslateUi();
};

#endif // ALLOWPROCESSBUTTON_H
