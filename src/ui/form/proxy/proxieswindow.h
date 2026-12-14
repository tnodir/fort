#ifndef PROXIESWINDOW_H
#define PROXIESWINDOW_H

#include <form/controls/listwindow.h>

class QLabel;

class ProxiesController;
class ProxyEditDialog;

struct ProxyRelayStatus;

class ProxiesWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit ProxiesWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowProxies; }
    QString windowIconPath() const override { return ":/icons/link.png"; }
    QString helpSection() const override { return "proxies"; }
    QString iniGroup() const override;

    ProxiesController *ctrl() const;

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

    static ProxyEditDialog *showProxyEditDialog(int proxyId, QWidget *parent);

protected:
    int listMaxCount() const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

protected slots:
    void retranslateUi() override;
    void retranslateWindowTitle() override;

private:
    void setupHeader();
    void setupRelayStatus();
    void setupTableProxiesHeader();

    void updateRelayStatus();

    static QString relayStatusText(const ProxyRelayStatus &status);

private:
    QLabel *m_iconRelayError = nullptr;
    QLabel *m_labelRelayStatus = nullptr;

    ProxyEditDialog *m_formProxyEdit = nullptr;
};

#endif // PROXIESWINDOW_H
