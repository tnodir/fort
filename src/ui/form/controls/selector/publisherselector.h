#ifndef PUBLISHERSELECTOR_H
#define PUBLISHERSELECTOR_H

#include <QWidget>

#include <conf/publisher.h>

QT_FORWARD_DECLARE_CLASS(QToolButton)

class LineEdit;

// A publisher of the Publishers window's ones, enabled or not
class PublisherSelector : public QWidget
{
    Q_OBJECT

public:
    explicit PublisherSelector(QWidget *parent = nullptr);

    const Publisher &publisher() const { return m_publisher; }
    void setPublisher(const Publisher &publisher);

    void retranslateUi();

signals:
    void publisherChanged();

private:
    void refreshPublisher();
    void updatePublisherName();

    void setupUi();
    void setupController();

    void selectPublisherDialog();

private:
    LineEdit *m_editPublisherName = nullptr;
    QToolButton *m_btSelectPublisher = nullptr;

    Publisher m_publisher;
};

#endif // PUBLISHERSELECTOR_H
