#ifndef PROGMOREPAGE_H
#define PROGMOREPAGE_H

#include "progbasepage.h"

struct ProgramFileOptions;

class ProgMorePage : public ProgBasePage
{
    Q_OBJECT

public:
    explicit ProgMorePage(ProgramEditController *ctrl = nullptr, QWidget *parent = nullptr);

    QString helpSection() const override { return "more-tab"; }

public slots:
    void fillApp(App &app) const override;
    void fillAppFile(App &app, ProgramFileOptions &opt) const;

protected slots:
    void onPageInitialize(const App &app) override;

    void onRetranslateUi() override;

private:
    void setupController();
    void setupUi();
    void setupOptions();
    void setupLogConn();

    void updateCheckFileChanges(const QString &normPath);
    void updateAcceptFileChanges();

private:
    QCheckBox *m_cbKillChild = nullptr;
    QCheckBox *m_cbParked = nullptr;
    QCheckBox *m_cbCheckFileChanges = nullptr;
    QCheckBox *m_cbAcceptFileChanges = nullptr;
    QCheckBox *m_cbLogStat = nullptr;
    QCheckBox *m_cbLogAllowedConn = nullptr;
    QCheckBox *m_cbLogBlockedConn = nullptr;
};

#endif // PROGMOREPAGE_H
