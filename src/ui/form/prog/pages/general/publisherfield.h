#ifndef PUBLISHERFIELD_H
#define PUBLISHERFIELD_H

#include <QWidget>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>

class App;
class FileSignatureField;
class PublisherSelector;

// An exact path: its file's signature. A mask: the required publisher of its files.
class PublisherField : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherField(QWidget *parent = nullptr);

    Publisher publisher() const;

    void initialize(const App &app, bool isWildcard);

    void setWildcard(bool isWildcard);

    void setAppInfo(const AppInfo &appInfo);

public slots:
    void retranslateUi();

private:
    void setupUi();

    void updateWildcard();

private:
    bool m_isWildcard = false;

    PublisherSelector *m_publisherSelector = nullptr;
    FileSignatureField *m_fileSignatureField = nullptr;

    Publisher m_currentPublisher; // the exact path's saved one
};

#endif // PUBLISHERFIELD_H
