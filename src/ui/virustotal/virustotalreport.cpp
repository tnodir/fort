#include "virustotalreport.h"

namespace {

inline constexpr qint64 DAY_SECS = 24 * 60 * 60;

}

qint64 VirusTotalReport::validSecs() const
{
    switch (status) {
    case StatusFound:
        return isAnalyzed() ? 7 * DAY_SECS : DAY_SECS;
    case StatusNotFound:
        return DAY_SECS;
    default:
        return 0;
    }
}
