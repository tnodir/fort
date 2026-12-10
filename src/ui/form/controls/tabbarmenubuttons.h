#ifndef TABBARMENUBUTTONS_H
#define TABBARMENUBUTTONS_H

#include <QIcon>
#include <QObject>

QT_FORWARD_DECLARE_CLASS(QTabBar)
QT_FORWARD_DECLARE_CLASS(QToolButton)

// Gives the tabs of a tab bar, which isn't ours to subclass, our menu buttons:
// replaces the close buttons Qt adds to the inserted tabs
class TabBarMenuButtons : public QObject
{
    Q_OBJECT

public:
    explicit TabBarMenuButtons(QTabBar *tabBar);

signals:
    void menuRequested(int index, const QPoint &globalPos);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTabBar *tabBar() const;

    void scheduleUpdateButtons();
    void updateButtons();

    QToolButton *createButton(const QSize &size);

private:
    bool m_updateScheduled = false;

    QIcon m_menuIcon;
};

#endif // TABBARMENUBUTTONS_H
