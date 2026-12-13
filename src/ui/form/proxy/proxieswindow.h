#ifndef PROXIESWINDOW_H
#define PROXIESWINDOW_H

#include <form/controls/listwindow.h>

class ProxiesController;
class ProxyEditDialog;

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

protected:
    int listMaxCount() const override;
    QString removeConfirmText() const override;

    void addNewItem() override;
    void editItem(int row) override;
    void deleteItem(int row) override;

protected slots:
    void retranslateWindowTitle() override;

private:
    void setupTableProxiesHeader();

private:
    ProxyEditDialog *m_formProxyEdit = nullptr;
};

#endif // PROXIESWINDOW_H
