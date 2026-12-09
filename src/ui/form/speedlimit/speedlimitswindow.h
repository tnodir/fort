#ifndef SPEEDLIMITSWINDOW_H
#define SPEEDLIMITSWINDOW_H

#include <form/controls/listwindow.h>

QT_FORWARD_DECLARE_CLASS(QTimer)

class SpeedLimitEditDialog;
class SpeedLimitsController;

struct SpeedLimitRow;

class SpeedLimitsWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit SpeedLimitsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowSpeedLimits; }
    QString windowIconPath() const override { return ":/icons/speedometer.png"; }
    QString helpSection() const override { return "speed-limits"; }
    QString iniGroup() const override;

    SpeedLimitsController *ctrl() const;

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
    void setupTableSpeedLimits();
    void setupTableSpeedLimitsHeader();
    void setupStatusTimer();

    void updateStatusTimer();

    void openSpeedLimitEditForm(const SpeedLimitRow &speedLimitRow);

private:
    QTimer *m_statusTimer = nullptr;

    SpeedLimitEditDialog *m_formSpeedLimitEdit = nullptr;
};

#endif // SPEEDLIMITSWINDOW_H
