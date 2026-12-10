#ifndef ALLOWPUBLISHERFIELD_H
#define ALLOWPUBLISHERFIELD_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QCheckBox)

class AppInfo;

class AllowPublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit AllowPublisherField(QWidget *parent = nullptr);

    QCheckBox *cbAllow() const { return m_cbAllow; }

    // The file's publisher is allowed instead of the file
    bool isChecked() const;

    void initialize(bool offered);

    // Shown for the file with a valid signature
    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void updateVisible();

private:
    bool m_offered = false;
    bool m_isSignValid = false;

    QCheckBox *m_cbAllow = nullptr;
};

#endif // ALLOWPUBLISHERFIELD_H
