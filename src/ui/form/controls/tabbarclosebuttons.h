#ifndef TABBARCLOSEBUTTONS_H
#define TABBARCLOSEBUTTONS_H

#include <QIcon>
#include <QObject>

QT_FORWARD_DECLARE_CLASS(QTabBar)
QT_FORWARD_DECLARE_CLASS(QToolButton)

// Makes the tabs of a tab bar, which isn't ours to subclass, closable by our close buttons:
// replaces the close buttons Qt adds to the inserted tabs
class TabBarCloseButtons : public QObject
{
    Q_OBJECT

public:
    explicit TabBarCloseButtons(QTabBar *tabBar);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTabBar *tabBar() const;

    void scheduleUpdateButtons();
    void updateButtons();

    QToolButton *createButton(const QWidget *qtButton);

private:
    bool m_updateScheduled = false;

    QIcon m_closeIcon;
};

#endif // TABBARCLOSEBUTTONS_H
