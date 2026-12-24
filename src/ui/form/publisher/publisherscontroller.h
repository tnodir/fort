#ifndef PUBLISHERSCONTROLLER_H
#define PUBLISHERSCONTROLLER_H

#include <form/basecontroller.h>

class Publisher;

class PublishersController : public BaseController
{
    Q_OBJECT

public:
    explicit PublishersController(QObject *parent = nullptr);

protected:
    QString errorTitle() const override;

public slots:
    // The file's root is appended to the known publisher's ones
    bool trustPublisher(const Publisher &filePublisher);
    bool removePublisherRoots(const QString &signer, const QStringList &roots);
    void deleteTrustedPublisher(quint16 publisherId);
};

#endif // PUBLISHERSCONTROLLER_H
