#ifndef VIRUSTOTALUTIL_H
#define VIRUSTOTALUTIL_H

#include <QByteArray>

#include "virustotalreport.h"

class VirusTotalUtil
{
public:
    // The reply of "GET /api/v3/files/{hash}"; the status code is 0 on a network error.
    // The check's time isn't set
    static VirusTotalReport parseReply(int statusCode, const QByteArray &data);
};

#endif // VIRUSTOTALUTIL_H
