#include "platform/DiscordSockets.h"

#include <QDir>

namespace katsodi {

QStringList discordSocketNames(const QProcessEnvironment &environment, bool unixPaths)
{
    QStringList names;
    if (!unixPaths) {
        for (int n = 0; n < 10; ++n)
            names << QStringLiteral("discord-ipc-%1").arg(n);
        return names;
    }
    QStringList folders;
    const auto add = [&folders](const QString &folder) {
        const QString clean = QDir::cleanPath(folder);
        if (!folder.isEmpty() && QDir::isAbsolutePath(clean) && !folders.contains(clean))
            folders << clean;
    };
    const QString runtime = environment.value(QStringLiteral("XDG_RUNTIME_DIR"));
    if (!runtime.isEmpty()) {
        add(runtime);
        add(runtime + QStringLiteral("/app/com.discordapp.Discord"));
        add(runtime + QStringLiteral("/snap.discord"));
    }
    add(environment.value(QStringLiteral("TMPDIR")));
    add(QStringLiteral("/tmp"));
    for (int n = 0; n < 10; ++n)
        for (const QString &folder : std::as_const(folders))
            names << QStringLiteral("%1/discord-ipc-%2").arg(folder).arg(n);
    return names;
}

QStringList discordSocketNames()
{
#ifdef Q_OS_WIN
    return discordSocketNames(QProcessEnvironment::systemEnvironment(), false);
#else
    return discordSocketNames(QProcessEnvironment::systemEnvironment(), true);
#endif
}

} // namespace katsodi
