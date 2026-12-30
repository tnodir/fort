#ifndef MENUBUTTON_H
#define MENUBUTTON_H

#include "toolbutton.h"

class MenuButton : public ToolButton
{
    Q_OBJECT

public:
    explicit MenuButton(QWidget *parent = nullptr);

private:
    void setupUi();
    void retranslateUi();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    bool m_trayPressed : 1 = false;
};

#endif // MENUBUTTON_H
