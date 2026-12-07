// Windows: memory and the "animation effects" switch (moved here unchanged
// from Preferences.cpp: both are read when asked).
#include "platform/SystemInfo.h"

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace katsodi {

SystemInfo::SystemInfo() = default;

void SystemInfo::refresh() {}

bool SystemInfo::animationsOff() const
{
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0))
        return enabled == FALSE;
    return false;
}

quint64 SystemInfo::physicalMemory() const
{
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return status.ullTotalPhys;
    return 0; // unknown: never counts as "weak"
}

} // namespace katsodi
