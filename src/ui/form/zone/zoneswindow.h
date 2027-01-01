#ifndef ZONESWINDOW_H
#define ZONESWINDOW_H

#include <form/controls/listwindow.h>

class Zone;
class ZoneEditDialog;
class ZonesController;

class ZonesWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit ZonesWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowZones; }
    QString windowIconPath() const override { return ":/icons/ip_class.png"; }
    QString helpSection() const override { return "zones"; }
    QString iniGroup() const override;

    ZonesController *ctrl() const;

    void selectZone(int zoneId);

    void saveWindowState(bool wasVisible) override;
    void restoreWindowState() override;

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
    void setupSaveAsText();
    void setupTaskRun();
    void setupTableZonesHeader();
    void setupTableZonesChanged();

    void openZoneEditForm(const Zone &zone);

    void saveZoneAsText();
    void updateZone(const Zone &zone);
    void downloadZones();

private:
    QToolButton *m_btSaveAsText = nullptr;
    QToolButton *m_btUpdateZones = nullptr;

    ZoneEditDialog *m_formZoneEdit = nullptr;
};

#endif // ZONESWINDOW_H
