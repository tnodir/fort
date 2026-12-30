#ifndef SCENARIOINFO_H
#define SCENARIOINFO_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QLabel)

// The info on the active Scenario, hidden while there is one Scenario only
class ScenarioInfo : public QWidget
{
    Q_OBJECT

public:
    explicit ScenarioInfo(QWidget *parent = nullptr);

    // The text with "%1" for the active Scenario's name; an empty one hides the info
    void setInfoText(const QString &text);

private:
    void setupUi();
    void setupController();

    void updateInfo();

private:
    QLabel *m_label = nullptr;

    QString m_infoText;
};

#endif // SCENARIOINFO_H
