#ifndef PUBLISHERSCONTROLLER_H
#define PUBLISHERSCONTROLLER_H

#include <form/basecontroller.h>

class Publisher;

class PublishersController : public BaseController
{
    Q_OBJECT

public:
    explicit PublishersController(QObject *parent = nullptr);

    // The file's root is appended to the known publisher's ones
    static bool trustFilePublisher(const Publisher &filePublisher, const QString &errorTitle);

protected:
    QString errorTitle() const override;

public slots:
    bool trustPublisher(const Publisher &filePublisher);
    bool removePublisherRoots(const QString &signer, const QStringList &roots);
    void deleteTrustedPublisher(quint16 publisherId);
};

#endif // PUBLISHERSCONTROLLER_H
