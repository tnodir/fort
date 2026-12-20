#ifndef PUBLISHERFIELD_H
#define PUBLISHERFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)

class App;
class FileSignatureField;
class PublisherSelector;

// An exact path: its file's signature, the trusted publisher is the file's one.
// A mask: the required publisher of its files.
class PublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherField(QWidget *parent = nullptr);

    // The Program's publisher: an exact path's one only with the trust. Without an id, when it's
    // the file's one, with the file's root.
    Publisher publisher() const;

    // The asked Program is allowed, while its publisher is enabled
    bool isTrustPublisher() const;

    void initialize(const App &app, bool isWildcard);

    void setWildcard(bool isWildcard);
    void setAsked(bool isAsked);

    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();
    void setupController();

    void refreshPublisher();
    void resetPublisher();

    void updateWildcard();
    void updateTrust();

    Publisher trustablePublisher() const;
    bool isFileSignerKnown() const;
    bool isPublisherFile(const Publisher &publisher) const;

    QString trustToolTip() const;

private:
    bool m_isWildcard = false;
    bool m_isAsked = false;

    AppInfo::SignStatus m_signStatus = AppInfo::SignNone;

    PublisherSelector *m_publisherSelector = nullptr;
    FileSignatureField *m_fileSignatureField = nullptr;
    QCheckBox *m_cbTrustPublisher = nullptr;

    Publisher m_currentPublisher; // the exact path's saved one, till its file is of another
    Publisher m_filePublisher; // of the file's valid signature
};

#endif // PUBLISHERFIELD_H
