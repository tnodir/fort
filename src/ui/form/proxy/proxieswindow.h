#ifndef PROXIESWINDOW_H
#define PROXIESWINDOW_H

#include <form/controls/formwindow.h>

class HeaderButtons;
class ProxiesController;
class ProxyEditDialog;
class TableView;

struct ProxyRow;

class ProxiesWindow : public FormWindow
{
    Q_OBJECT

public:
    explicit ProxiesWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowProxies; }
    QString windowIconPath() const override { return ":/icons/link.png"; }
    QString helpSection() const override { return "proxies"; }
    QString iniGroup() const override;

    ProxiesController *ctrl() const { return m_ctrl; }

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

private:
    void setupController();

    void retranslateUi();

    void setupUi();
    QLayout *setupHeader();
    void setupTableProxies();
    void setupTableProxiesHeader();
    void setupTableProxiesChanged();
    void setupProxyListModelChanged();

    void addNewProxy();
    void editSelectedProxy();

    void openProxyEditForm(const ProxyRow &proxyRow);

    void deleteProxy(int row);
    void deleteSelectedProxy();

    int proxyListCurrentIndex() const;

private:
    ProxiesController *m_ctrl = nullptr;

    QPushButton *m_btEdit = nullptr;
    QAction *m_actAddProxy = nullptr;
    QAction *m_actEditProxy = nullptr;
    QAction *m_actRemoveProxy = nullptr;
    HeaderButtons *m_headerButtons = nullptr;
    TableView *m_proxyListView = nullptr;

    ProxyEditDialog *m_formProxyEdit = nullptr;
};

#endif // PROXIESWINDOW_H
