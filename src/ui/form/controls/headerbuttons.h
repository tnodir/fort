#ifndef HEADERBUTTONS_H
#define HEADERBUTTONS_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QFrame)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class HeaderButtons : public QWidget
{
    Q_OBJECT

public:
    explicit HeaderButtons(int optionsTabIndex = 0, QWidget *parent = nullptr);

    void setSeparatorVisible(bool visible);
    void setButtonsVisible(bool visible);

private:
    void setupUi(int optionsTabIndex);

private:
    QFrame *m_separator = nullptr;
    QToolButton *m_btOptions = nullptr;
    QToolButton *m_btStatistics = nullptr;
    QToolButton *m_btMenu = nullptr;
};

#endif // HEADERBUTTONS_H
