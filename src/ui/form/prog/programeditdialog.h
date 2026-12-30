#ifndef PROGRAMEDITDIALOG_H
#define PROGRAMEDITDIALOG_H

#include <QPointer>

#include <functional>

#include <form/controls/formwindow.h>

class App;
class AppConnsWindow;
class AppPendingConnsWindow;
class Conn;
class ProgramEditController;
class ProgMainPage;

class ProgramEditDialog : public FormWindow
{
    Q_OBJECT

public:
    explicit ProgramEditDialog(QWidget *parent = nullptr);

    QString helpSection() const override;

    ProgramEditController *ctrl() const { return m_ctrl; }

    void initialize(const App &app, const QVector<qint64> &appIdList = {});

    bool isNew() const;

    virtual void addConnFilter(const Conn &conn);

protected:
    ProgramEditDialog(QWidget *parent, Qt::WindowFlags f);

    ProgMainPage *mainPage() const { return m_mainPage; }

    virtual void closeOnSave() { close(); }

    virtual AppConnsWindow *createConnsWindow();
    virtual AppPendingConnsWindow *createPendingConnsWindow();

    void hideEvent(QHideEvent *event) override;

protected slots:
    void retranslateUi();
    virtual void retranslateWindowTitle();

    virtual void onDefaultKeyPressed();

private:
    void setupController();

    void setupUi();
    void setupMainLayout();

    void switchConnsWindow(bool visible);
    void switchPendingConnsWindow(bool visible);

    void setupConnsWindow(AppConnsWindow *window, const std::function<void()> &onAboutToClose);
    void showConnsWindow(AppConnsWindow *window, bool visible);
    void closeConnsWindow(AppConnsWindow *window);
    void updateConnsWindow(AppConnsWindow *window);

    void updatePendingConnsCount();

private:
    ProgramEditController *m_ctrl = nullptr;

    ProgMainPage *m_mainPage = nullptr;

    QPointer<AppConnsWindow> m_connsWindow;
    QPointer<AppPendingConnsWindow> m_pendingConnsWindow;
};

#endif // PROGRAMEDITDIALOG_H
