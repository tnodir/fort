#ifndef CONNECTIONSWINDOW_H
#define CONNECTIONSWINDOW_H

#include <QPersistentModelIndex>

#include "connbasewindow.h"

QT_FORWARD_DECLARE_CLASS(QHBoxLayout)

class ConnFilterArea;
class ConnSearchModel;
class ConnectionsController;
class HeaderButtons;

class ConnectionsWindow : public ConnBaseWindow
{
    Q_OBJECT

public:
    explicit ConnectionsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowConnections; }
    QString windowIconPath() const override { return ":/icons/connect.png"; }
    QString helpSection() const override { return "connections"; }
    /* The window's ini group: its state and Auto scroll */
    QString iniGroup() const override;

    ConnectionsController *ctrl() const { return m_ctrl; }
    ConnSearchModel *connListModel() const { return m_connListModel; }

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

protected:
    static constexpr int connListHeaderVersion = 8;

    ConnectionsWindow(ConnSearchModel *connListModel, QWidget *parent, Qt::WindowFlags f);

    QHBoxLayout *headerLayout() const { return m_headerLayout; }
    TableView *connListView() const { return m_connListView; }

    void initialize();

    void restoreIniConnListHeader();

    void hideEditing();
    void hideGroupFilter();
    void hideClearAll();
    void hideFilter();
    void hideAutoScroll();
    void hideLogConnIcons();
    /* The Collected Connections' buttons show the flags only */
    void disableLogConnButtons();

    /* Whether the shown connections are collected by the conf's flags */
    virtual bool logAllowedConn() const;
    virtual bool logBlockedConn() const;

    void updateLogConnIcons();

    int connListCurrentIndex() const;

    TableView *currentConnView() const override { return m_connListView; }
    const ConnRow &currentConnRow() const override;
    QString selectedRowsAsFilter() const override;

    void setupRemoveActions(QMenu *menu) override;

    void setAppFilter(const App &app, const QString &appName) override;

    virtual QString clearAllConfirmText() const;
    virtual void clearAllConns();

protected slots:
    virtual void retranslateWindowTitle();

private:
    void saveLogConnFlags();

    void setupController();

    void retranslateUi();

    void setupUi();
    QLayout *setupHeader();
    void setupHeaderConnections();
    void setupFilter();
    void setupGroupFilterConnections() const;
    void setupConnsCount();
    void updateConnsCount();
    void setupAutoScroll();
    void setupLogConnIcons();
    void setupTableConnList();
    void setupTableConnListHeader();
    void setupTableConnsChanged();

    void doAutoScroll();

    void saveTopRow();
    void restoreTopRow();

    void restoreIniAutoScroll();
    void updateAutoScroll();
    void setupAutoScrollConnections();
    void setupKeepScrollConnections();

    void deleteSelectedConns();
    void deleteConnsTill(int row);

    QString clearConnsConfirmText() const;
    void clearConns();

private:
    int m_topRowOffset = 0;

    ConnectionsController *m_ctrl = nullptr;
    ConnSearchModel *m_connListModel = nullptr;

    QHBoxLayout *m_headerLayout = nullptr;
    QAction *m_actRemoveConns = nullptr;
    QAction *m_actRemoveConnsTill = nullptr;
    QAction *m_actRemoveAppConns = nullptr;
    QToolButton *m_btClearAll = nullptr;
    ConnFilterArea *m_filterArea = nullptr;
    QLabel *m_labelConnsCount = nullptr;
    QCheckBox *m_cbAutoScroll = nullptr;
    QWidget *m_logConnIcons = nullptr;
    QToolButton *m_btLogAllowedConn = nullptr;
    QToolButton *m_btLogBlockedConn = nullptr;
    QLabel *m_iconLogAlertedConn = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    TableView *m_connListView = nullptr;

    QPersistentModelIndex m_topRowIndex;

    QList<QMetaObject::Connection> m_scrollConnections;

    QList<QWidget *> m_editWidgets; // the Edit button and its separator
    QList<QWidget *> m_clearAllWidgets; // the Clear All button and its separator
};

#endif // CONNECTIONSWINDOW_H
