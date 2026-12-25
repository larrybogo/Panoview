#pragma once

#include <QString>

#ifndef PANOVIEW_VERSION
#define PANOVIEW_VERSION "1.1.0"
#endif

inline QString panoViewVersion()
{
    return QStringLiteral(PANOVIEW_VERSION);
}
