#ifndef ALLOWTIMEBUTTON_H
#define ALLOWTIMEBUTTON_H

#include "toolbutton.h"

// Allows without a time limit by a click, or for the menu's time
class AllowTimeButton : public ToolButton
{
    Q_OBJECT

public:
    // The menu lists the times not shorter than minSeconds
    explicit AllowTimeButton(int minSeconds, QWidget *parent = nullptr);

    void retranslateUi(const QString &text, const QString &toolTip);

signals:
    // 0 seconds: without a time limit
    void allowRequested(quint32 seconds);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void setupUi(int minSeconds);
};

#endif // ALLOWTIMEBUTTON_H
