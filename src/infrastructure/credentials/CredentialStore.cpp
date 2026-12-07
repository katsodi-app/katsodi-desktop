#include "infrastructure/credentials/CredentialStore.h"

// The store itself is platform code: src/platform/win/CredentialStoreWin.cpp
// (Credential Manager) and src/platform/linux/CredentialStoreSecret.cpp
// (Secret Service). Elsewhere the session stays in memory only.

namespace katsodi {

CredentialStore::CredentialStore(QString target) : m_target(std::move(target)) {}

#if !defined(Q_OS_WIN) && !defined(Q_OS_LINUX)

bool CredentialStore::available() const { return false; }
std::optional<QString> CredentialStore::read() const { return std::nullopt; }
bool CredentialStore::write(const QString &) const { return false; }
void CredentialStore::remove() const {}

#endif

} // namespace katsodi
