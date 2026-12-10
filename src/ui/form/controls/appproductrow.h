#ifndef APPPRODUCTROW_H
#define APPPRODUCTROW_H

#include <QWidget>

QT_FORWARD_DECLARE_CLASS(QLabel)

class AppInfo;

// The program's publisher (the signer or the file's version info) and product
class AppProductRow : public QWidget
{
    Q_OBJECT

public:
    explicit AppProductRow(QWidget *parent = nullptr);

    // The product's name is clipped by the lack of width, not the company's one
    void setProductNameClipped();

    void setAppInfo(const AppInfo &appInfo);

    void retranslateUi();

private:
    void setupUi();

    void refreshPublisherToolTip();

private:
    QLabel *m_iconCompany = nullptr;
    QLabel *m_labelCompanyName = nullptr;
    QLabel *m_labelNoPublisher = nullptr;
    QLabel *m_labelSignStatus = nullptr;
    QLabel *m_labelProductName = nullptr;

    QString m_signerSubject; // of a valid signature only
};

#endif // APPPRODUCTROW_H
