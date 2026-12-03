#ifndef REPORTCONTROLLER_H
#define REPORTCONTROLLER_H

#include <form/basecontroller.h>

class ReportController : public BaseController
{
    Q_OBJECT

public:
    explicit ReportController(QObject *parent = nullptr);

public slots:
    void createReport();
};

#endif // REPORTCONTROLLER_H
