// Linux system information (LINUX_APP_SPEC 9.6). Every source is optional:
// without a portal or a session bus the values stay "unknown", which never
// counts as weak hardware or as "animations off".
#include "platform/SystemInfo.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QFile>
#include <QFileSystemWatcher>
#include <QStandardPaths>

#include <sys/sysinfo.h>

namespace katsodi {
namespace {

const QString portalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString portalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString settingsInterface = QStringLiteral("org.freedesktop.portal.Settings");

QVariant unwrap(QVariant value)
{
    // Read (version 1) wraps the value twice; ReadOne once.
    while (value.canConvert<QDBusVariant>() && value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

/** A portal setting, or an invalid QVariant when there is none. */
QVariant portalSetting(const QString &group, const QString &key)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return {};
    for (const char *method : {"ReadOne", "Read"}) {
        QDBusMessage call = QDBusMessage::createMethodCall(portalService, portalPath, settingsInterface,
                                                           QString::fromLatin1(method));
        call << group << key;
        const QDBusMessage reply = bus.call(call, QDBus::Block, 1500);
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
            return unwrap(reply.arguments().first());
    }
    return {};
}

QString kdeglobals()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals");
}

/** Listens to the portal's SettingChanged and the power profile. */
class Watcher : public QObject {
    Q_OBJECT
public:
    explicit Watcher(std::function<void()> changed) : m_changed(std::move(changed))
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            bus.connect(portalService, portalPath, settingsInterface, QStringLiteral("SettingChanged"), this,
                        SLOT(settingChanged(QString, QString, QDBusVariant)));
            bus.connect(portalService, portalPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                        QStringLiteral("PropertiesChanged"), this, SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
        }
        if (QFile::exists(kdeglobals())) {
            m_files.addPath(kdeglobals());
            connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
                // Editors replace the file: watch the new one.
                if (!m_files.files().contains(path) && QFile::exists(path))
                    m_files.addPath(path);
                m_changed();
            });
        }
    }

private slots:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &)
    {
        if ((group == QLatin1StringView("org.freedesktop.appearance") && key == QLatin1StringView("reduced-motion"))
            || (group == QLatin1StringView("org.gnome.desktop.interface") && key == QLatin1StringView("enable-animations")))
            m_changed();
    }
    void propertiesChanged(const QString &interface, const QVariantMap &, const QStringList &)
    {
        if (interface == QLatin1StringView("org.freedesktop.portal.PowerProfileMonitor"))
            m_changed();
    }

private:
    std::function<void()> m_changed;
    QFileSystemWatcher m_files;
};

bool readAnimationsOff()
{
    // 1. The portal's own key (xdg-desktop-portal 1.19+): 1 = reduce.
    const QVariant reduced = portalSetting(QStringLiteral("org.freedesktop.appearance"), QStringLiteral("reduced-motion"));
    if (reduced.isValid())
        return reduced.toUInt() == 1;
    // 2. GNOME's switch, through the portal (works inside Flatpak too).
    const QVariant gnome = portalSetting(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("enable-animations"));
    if (gnome.isValid())
        return !gnome.toBool();
    // 3. KDE Plasma's animation speed set to "instant".
    return SystemInfo::kdeAnimationsOff(kdeglobals());
}

bool readPowerSaver()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(portalService, portalPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                       QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.portal.PowerProfileMonitor") << QStringLiteral("power-saver-enabled");
    const QDBusMessage reply = bus.call(call, QDBus::Block, 1500);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return false;
    return unwrap(reply.arguments().first()).toBool();
}

} // namespace

SystemInfo::SystemInfo()
{
    refresh();
    // Lives as long as the process (the instance is a function-local static).
    auto *watcher = new Watcher([this] { refresh(); });
    watcher->setParent(this);
}

void SystemInfo::refresh()
{
    setAnimationsOff(readAnimationsOff());
    setPowerSaver(readPowerSaver());
}

bool SystemInfo::animationsOff() const
{
    return m_animationsOff;
}

quint64 SystemInfo::physicalMemory() const
{
    struct sysinfo info {};
    quint64 total = 0;
    if (::sysinfo(&info) == 0)
        total = quint64(info.totalram) * quint64(info.mem_unit ? info.mem_unit : 1);
    // A container's limit (cgroup v2) counts when it is smaller.
    QFile own(QStringLiteral("/proc/self/cgroup"));
    if (own.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : own.readAll().split('\n'))
            if (line.startsWith("0::")) {
                QFile limit(QStringLiteral("/sys/fs/cgroup") + QString::fromUtf8(line.mid(3)) + QStringLiteral("/memory.max"));
                if (limit.open(QIODevice::ReadOnly))
                    total = cappedMemory(total, limit.read(64));
            }
    }
    return total;
}

} // namespace katsodi

#include "SystemInfoLinux.moc"
