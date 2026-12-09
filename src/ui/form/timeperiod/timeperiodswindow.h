#ifndef TIMEPERIODSWINDOW_H
#define TIMEPERIODSWINDOW_H

#include <form/controls/listwindow.h>

class TimePeriodEditDialog;
class TimePeriodsController;

struct TimePeriodRow;

class TimePeriodsWindow : public ListWindow
{
    Q_OBJECT

public:
    explicit TimePeriodsWindow(QWidget *parent = nullptr);

    WindowCode windowCode() const override { return WindowTimePeriods; }
    QString windowIconPath() const override { return ":/icons/clock.png"; }
    QString helpSection() const override { return "time-periods"; }
    QString iniGroup() const override;

    TimePeriodsController *ctrl() const;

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
    void setupTableTimePeriodsHeader();

    void openTimePeriodEditForm(const TimePeriodRow &timePeriodRow);

private:
    TimePeriodEditDialog *m_formTimePeriodEdit = nullptr;
};

#endif // TIMEPERIODSWINDOW_H
