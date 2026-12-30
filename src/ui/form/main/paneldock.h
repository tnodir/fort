#ifndef PANELDOCK_H
#define PANELDOCK_H

#include <QDockWidget>

QT_FORWARD_DECLARE_CLASS(QAction)
QT_FORWARD_DECLARE_CLASS(QLabel)
QT_FORWARD_DECLARE_CLASS(QMenu)
QT_FORWARD_DECLARE_CLASS(QToolButton)

class ClipContainer;
class FormWindow;

class PanelDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit PanelDock(FormWindow *formWindow, QWidget *parent = nullptr);

    FormWindow *formWindow() const { return m_formWindow; }

    void takeFormWindow();

    void popupWindowMenu(const QPoint &globalPos);

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void undockFormWindow();
    void showFormWindowHelp();
    void closeFormWindow();

    void onDroppedFloating();

    void retranslateUi();

    void setupUi();
    void setupWindowMenu();
    QWidget *setupTitleBar();

    void updateTitle();

private:
    FormWindow *m_formWindow = nullptr;

    QLabel *m_iconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    ClipContainer *m_headerArea = nullptr;
    QToolButton *m_btClose = nullptr;

    QMenu *m_windowMenu = nullptr;
    QAction *m_actUndock = nullptr;
    QAction *m_actHelp = nullptr;
    QAction *m_actClose = nullptr;
};

#endif // PANELDOCK_H
