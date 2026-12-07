#pragma once

#include <QProcessEnvironment>
#include <QStringList>

namespace katsodi {

/**
 * Where Discord's IPC endpoint may be, in the order to try (LINUX_APP_SPEC
 * 9.12). Windows: the pipe names discord-ipc-0…9. Unix: for n = 0…9, the
 * socket in $XDG_RUNTIME_DIR, in Discord's Flatpak and Snap folders, then in
 * $TMPDIR and /tmp. Each entry is what QLocalSocket::connectToServer takes.
 * `unixPaths` is a parameter so the unit tests cover both on any host.
 */
QStringList discordSocketNames(const QProcessEnvironment &environment, bool unixPaths);
QStringList discordSocketNames();

} // namespace katsodi
