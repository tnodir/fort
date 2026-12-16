#ifndef TRUSTPUBLISHERFIELD_H
#define TRUSTPUBLISHERFIELD_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QCheckBox)

class AppInfo;

class TrustPublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit TrustPublisherField(QWidget *parent = nullptr);

    QCheckBox *cbTrust() const { return m_cbTrust; }

    // The file's publisher is trusted
    bool isChecked() const;

    void initialize(bool offered);

    // Shown for the file with a valid signature, not excluded from the trusted publishers
    void setAppInfo(const AppInfo &appInfo, const QString &appPath);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void updateVisible();

private:
    bool m_offered = false;
    bool m_isCovered = false;
    bool m_isAnotherRoot = false; // the publisher is known by another root

    QCheckBox *m_cbTrust = nullptr;
};

#endif // TRUSTPUBLISHERFIELD_H
