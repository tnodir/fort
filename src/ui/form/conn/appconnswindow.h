#ifndef APPCONNSWINDOW_H
#define APPCONNSWINDOW_H

#include "connectionswindow.h"

class App;
class AppConnSearchModel;
class Conn;
class LineEdit;

class AppConnsWindow : public ConnectionsWindow
{
    Q_OBJECT

public:
    explicit AppConnsWindow(const App &app, QWidget *parent = nullptr, QWidget *opener = nullptr);

    AppConnSearchModel *appConnListModel() const;

    WindowCode windowCode() const override { return WindowNone; }
    QString helpSection() const override { return "program-connections-window"; }

    void setApp(const App &app);

    void setAddFilterVisible(bool visible);

    void restoreWindowState() override;

signals:
    void addFilterRequested(const Conn &conn);

protected:
    QString iniGroup() const override;
    QString captureIniGroup() const override;

    void addConnFilter(const ConnRow &connRow) override;

    QString clearAllConfirmText() const override;
    void clearAllConns() override;

    AppConnsWindow(const App &app, QWidget *parent, Qt::WindowFlags f);
    AppConnsWindow(
            AppConnSearchModel *connListModel, const App &app, QWidget *parent, Qt::WindowFlags f);

    void hideAppName();

    /* The window isn't held by the Window Manager: it saves its state on close */
    void setupWindow();

    /* The alert's window keeps its position too */
    void restoreAlertWindowState();

    void updateProgramColumnHidden();

    bool logAllowedConn() const override;
    bool logBlockedConn() const override;

protected slots:
    void retranslateWindowTitle() override;

private:
    void setupUi();
    void setupEditAppName();
    void setupAddFilter();

    bool updateApp(const App &app);

    void moveNextToOwner();

private:
    bool m_appLogAllowedConn : 1 = true;
    bool m_appLogBlockedConn : 1 = true;

    LineEdit *m_editAppName = nullptr;
    QWidget *m_appNameSeparator = nullptr;
    QWidget *m_opener = nullptr;
};

#endif // APPCONNSWINDOW_H
