#ifndef APPOPTIONMENU_H
#define APPOPTIONMENU_H

#include <QMenu>
#include <QVector>

#include <functional>

#include <conf/app.h>

QT_FORWARD_DECLARE_CLASS(QActionGroup)

// The programs' option, selected by its id: checked, if it's the same of all the programs
class AppOptionMenu : public QMenu
{
    Q_OBJECT

public:
    using FillFunc = std::function<void(AppOptionMenu &menu)>;

    explicit AppOptionMenu(const QString &iconPath, quint8 App::*option, const FillFunc &fillFunc,
            QWidget *parent = nullptr);

    // For the fillFunc
    QAction *addOption(const QString &text, int optionId);

    void setAppIdList(const QVector<qint64> &appIdList);

signals:
    void optionSelected(const QVector<qint64> &appIdList, quint8 optionId);

private:
    void setupUi(const QString &iconPath);

    int commonOptionId() const;

private:
    int m_checkedOptionId = 0;

    quint8 App::*const m_option;

    QActionGroup *m_optionActions = nullptr;

    QVector<qint64> m_appIdList;

    const FillFunc m_fillFunc;
};

#endif // APPOPTIONMENU_H
