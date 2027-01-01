#ifndef CONNBASEWINDOW_H
#define CONNBASEWINDOW_H

#include <functional>

#include <form/controls/formwindow.h>

QT_FORWARD_DECLARE_CLASS(QAbstractItemModel)

class App;
class AppInfoRow;
class LookupMenu;
class SearchField;
class TableView;

struct ConnRow;

// The base of the windows listing connections: the Edit menu of the current row, the search and
// the row's program info
class ConnBaseWindow : public FormWindow
{
    Q_OBJECT

protected:
    explicit ConnBaseWindow(QWidget *parent = nullptr, Qt::WindowFlags f = {});

    QPushButton *editButton() const { return m_btEdit; }
    QAction *addFilterAction() const { return m_actAddFilter; }
    QAction *addProgramAction() const { return m_actAddProgram; }
    QAction *filterAppAction() const { return m_actFilterApp; }
    QAction *clearAllAction() const { return m_actClearAll; }
    SearchField *editSearch() const { return m_editSearch; }
    AppInfoRow *appInfoRow() const { return m_appInfoRow; }

    virtual TableView *currentConnView() const = 0;
    virtual const ConnRow &currentConnRow() const = 0;
    virtual QString selectedRowsAsFilter() const = 0;

    void setupEditMenu();
    void setupEditSearch(const std::function<void(const QString &text)> &onChanged);
    void setupEditConnections();
    void setupConnRowAction(
            QAction *action, const std::function<void(const ConnRow &connRow)> &func);

    // The window's own actions after "Filter by Program" and before "Clear All"
    virtual void setupFilterActions(QMenu * /*menu*/) { }
    virtual void setupRemoveActions(QMenu *menu) = 0;

    // By the Edit menu
    TableView *createConnView(QAbstractItemModel *model, const QString &objectName);

    // After the views: it shows the current row's program at once
    void setupAppInfoRow(const QList<TableView *> &views);

    void retranslateEditMenu();

    void setRowActionsEnabled(bool rowSelected, bool appSelected);

    // The actions of a connection, not of its program only
    void setConnActionsVisible(bool visible);

    void filterConnApp(const ConnRow &connRow);
    virtual void setAppFilter(const App &app, const QString &appName) = 0;

    virtual void addConnFilter(const ConnRow &connRow);

private:
    void setupProgramActions(QMenu *menu);
    void setupConnActions(QMenu *menu);

private:
    QPushButton *m_btEdit = nullptr;
    QAction *m_actAddFilter = nullptr;
    QAction *m_actAddProgram = nullptr;
    QAction *m_actFilterApp = nullptr;
    QAction *m_actCopyAsFilter = nullptr;
    QAction *m_actCopy = nullptr;
    LookupMenu *m_lookupMenu = nullptr;
    QAction *m_actFilterSim = nullptr;
    QAction *m_actClearAll = nullptr;
    QAction *m_actFind = nullptr;
    SearchField *m_editSearch = nullptr;
    AppInfoRow *m_appInfoRow = nullptr;
};

#endif // CONNBASEWINDOW_H
