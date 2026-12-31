#ifndef PROGRAMALERTWINDOW_H
#define PROGRAMALERTWINDOW_H

#include <QElapsedTimer>

#include <form/form_types.h>

#include "programeditdialog.h"

class ProgPendingPage;

class ProgramAlertWindow : public ProgramEditDialog
{
    Q_OBJECT

public:
    explicit ProgramAlertWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowProgramAlert; }
    QString windowIconPath() const override { return ":/icons/error.png"; }
    QString helpSection() const override { return "alerts"; }
    QString iniGroup() const override;

    bool isAutoActive() const;

    // Opened by the user: the put off programs are shown too
    void showPutOffApps();

    void addConnFilter(const Conn &conn) override;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    void onWindowClosed() override;

protected:
    void closeOnSave() override;

    AppConnsWindow *createConnsWindow() override;
    AppPendingConnsWindow *createPendingConnsWindow() override;

protected slots:
    void onAppDeleted(qint64 appId, const QString &appPath);

    void retranslateWindowTitle() override;

    void onDefaultKeyPressed() override;

private:
    void setupUi();
    void setupPendingPage();
    void setupPendingViewButton();

    void initialize();
    void initializeApp(const App &app);

    // Closes the window, when there is no next program
    void switchApp(const App &app);

    // Stay on the not blocked program saved by the card, while its connections asked by a Rule
    // are paused
    bool continueSavedApp();

    // By the user
    void switchPendingView(bool on);

    void showPendingPage(bool on);

    void onPendingConnsChanged();
    void onPendingConnsDecided();

private:
    bool m_withPutOff = false;

    ProgPendingPage *m_pendingPage = nullptr;
    QToolButton *m_btPendingView = nullptr;

    QElapsedTimer m_initTimer;
};

#endif // PROGRAMALERTWINDOW_H
