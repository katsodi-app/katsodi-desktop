#pragma once

#include <QObject>

namespace katsodi {

/**
 * What the system says about resources and motion (LINUX_APP_SPEC 9.6):
 * total memory, the desktop's "animations off" switch, the power-saver
 * profile and software rendering. One instance per process; Preferences
 * folds these into Auto resource mode and reduced motion.
 *
 * - Windows: GlobalMemoryStatusEx and SPI_GETCLIENTAREAANIMATION
 *   (src/platform/win/SystemInfoWin.cpp).
 * - Linux: sysinfo(2) capped by a cgroup memory limit; the desktop portal's
 *   reduced-motion / GNOME enable-animations, or KDE's animation factor,
 *   followed live; the PowerProfileMonitor portal
 *   (src/platform/linux/SystemInfoLinux.cpp).
 */
class SystemInfo : public QObject {
    Q_OBJECT
public:
    static SystemInfo &instance();

    /** Bytes of memory this app may use; 0 when unknown (never counts as weak). */
    quint64 physicalMemory() const;
    /** The desktop asked for no (or fewer) animations. */
    bool animationsOff() const;
    /** The power-saver profile is on (Linux; used by Auto mode only). */
    bool powerSaver() const { return m_powerSaver; }
    /** The scene is drawn without a GPU (llvmpipe, software back end). */
    bool softwareRendering() const { return m_software; }
    void setSoftwareRendering(bool on);

    /** Reads a KDE-style INI value; public for the unit tests. */
    static bool kdeAnimationsOff(const QString &kdeglobalsPath);
    /** The smaller of a total and a cgroup v2 memory.max text ("max" = none); public for tests. */
    static quint64 cappedMemory(quint64 total, const QByteArray &cgroupMax);

signals:
    void changed();

private:
    SystemInfo();
    void refresh();
    void setAnimationsOff(bool on);
    void setPowerSaver(bool on);

    bool m_animationsOff = false;
    bool m_powerSaver = false;
    bool m_software = false;
};

} // namespace katsodi
