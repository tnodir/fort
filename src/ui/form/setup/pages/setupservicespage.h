#ifndef SETUPSERVICESPAGE_H
#define SETUPSERVICESPAGE_H

#include "setupbasepage.h"

class SetupServicesPage : public SetupBasePage
{
    Q_OBJECT

public:
    explicit SetupServicesPage(OptionsController *ctrl, QWidget *parent = nullptr);

    QString iconPath() const override { return ":/icons/windows-48.png"; }
    QString title() const override;

protected:
    QString summaryText() const override;
    QString descriptionText() const override;
    QStringList hintTexts() const override;

protected slots:
    void onRetranslateUi() override;

private:
    void setupController();

    void setupUi();
    static QCheckBox *createServiceCheckBox(
            const QString &serviceName, const QString &displayName, bool toTrack);

    // The services aren't of the conf
    void onSaved();

    QStringList checkedServiceNames() const;

    void allowServices(const QStringList &serviceNames);
    void trackServices(const QStringList &serviceNames);

private:
    QList<QCheckBox *> m_cbServices;

    QLabel *m_labelTrack = nullptr;
};

#endif // SETUPSERVICESPAGE_H
