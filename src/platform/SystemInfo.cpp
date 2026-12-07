#include "platform/SystemInfo.h"

#include <QFile>
#include <QSettings>

namespace katsodi {

SystemInfo &SystemInfo::instance()
{
    static SystemInfo info;
    return info;
}

void SystemInfo::setSoftwareRendering(bool on)
{
    if (on != m_software) {
        m_software = on;
        emit changed();
    }
}

void SystemInfo::setAnimationsOff(bool on)
{
    if (on != m_animationsOff) {
        m_animationsOff = on;
        emit changed();
    }
}

void SystemInfo::setPowerSaver(bool on)
{
    if (on != m_powerSaver) {
        m_powerSaver = on;
        emit changed();
    }
}

bool SystemInfo::kdeAnimationsOff(const QString &kdeglobalsPath)
{
    if (!QFile::exists(kdeglobalsPath))
        return false;
    const QSettings kde(kdeglobalsPath, QSettings::IniFormat);
    bool ok = false;
    const double factor = kde.value(QStringLiteral("KDE/AnimationDurationFactor")).toDouble(&ok);
    return ok && factor <= 0.0;
}

quint64 SystemInfo::cappedMemory(quint64 total, const QByteArray &cgroupMax)
{
    bool ok = false;
    const quint64 limit = cgroupMax.trimmed().toULongLong(&ok);
    if (!ok || limit == 0)
        return total; // "max", empty or unreadable: no limit
    return total == 0 ? limit : std::min(total, limit);
}

} // namespace katsodi
