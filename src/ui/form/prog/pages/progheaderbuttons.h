#ifndef PROGHEADERBUTTONS_H
#define PROGHEADERBUTTONS_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QBoxLayout)
QT_FORWARD_DECLARE_CLASS(QToolButton)

// The Program's buttons in the header of its pages
class ProgHeaderButtons : public QWidget
{
    Q_OBJECT

public:
    explicit ProgHeaderButtons(QWidget *parent = nullptr);

    void setConnsActions(QAction *pendingConns, QAction *conns);

    void setPendingConnsVisible(bool visible);

    // Before the common buttons
    void addPageButton(QToolButton *bt);

private:
    void setupUi();

private:
    QBoxLayout *m_layout = nullptr;

    QToolButton *m_btPendingConns = nullptr;
    QToolButton *m_btConnections = nullptr;
    QToolButton *m_btMenu = nullptr;
};

#endif // PROGHEADERBUTTONS_H
