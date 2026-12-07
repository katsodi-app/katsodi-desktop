// Linux: the refresh token in the Secret Service (GNOME Keyring, KWallet 6,
// KeePassXC), LINUX_APP_SPEC section 9.4. libsecret is loaded at run time,
// so the app starts without it: available() is then false and the session
// stays in memory only (accountSessionOnly), as on a Windows without a store.
//
// - Schema watch.katsodi.Session; attributes "channel" (production or
//   development) and "target" (the store's name, so a test never touches
//   the real item). Label "Katsodi session".
// - Every call runs on its own thread: the desktop may show its unlock
//   dialog, and libsecret's synchronous calls run a private GLib loop that
//   must not mix with the interface's.
// - At most 8 KiB, UTF-8, as on Windows. The token never reaches a log.
#include "infrastructure/credentials/CredentialStore.h"

#include <QByteArray>

#include <dlfcn.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace katsodi {
namespace {

// The parts of libsecret's and GLib's ABI used here (stable since libsecret 0.18).
using gboolean = int;
struct GError {
    unsigned int domain;
    int code;
    char *message;
};
enum SecretSchemaFlags { SECRET_SCHEMA_NONE = 0, SECRET_SCHEMA_DONT_MATCH_NAME = 1 << 1 };
enum SecretSchemaAttributeType { SECRET_SCHEMA_ATTRIBUTE_STRING = 0 };
struct SecretSchemaAttribute {
    const char *name;
    SecretSchemaAttributeType type;
};
struct SecretSchema {
    const char *name;
    SecretSchemaFlags flags;
    SecretSchemaAttribute attributes[32];
    int reserved;
    void *reserved1, *reserved2, *reserved3, *reserved4, *reserved5, *reserved6, *reserved7;
};

using StoreFn = gboolean (*)(const SecretSchema *, const char *, const char *, const char *, void *, GError **, ...);
using LookupFn = char *(*)(const SecretSchema *, void *, GError **, ...);
using ClearFn = gboolean (*)(const SecretSchema *, void *, GError **, ...);
using FreeFn = void (*)(char *);
using ErrorFreeFn = void (*)(GError *);
using CancellableNewFn = void *(*)();
using CancelFn = void (*)(void *);
using UnrefFn = void (*)(void *);

struct Library {
    void *handle = nullptr;
    StoreFn store = nullptr;
    LookupFn lookup = nullptr;
    ClearFn clear = nullptr;
    FreeFn free = nullptr;
    ErrorFreeFn errorFree = nullptr;
    CancellableNewFn cancellableNew = nullptr;
    CancelFn cancel = nullptr;
    UnrefFn unref = nullptr;
    bool ok() const { return store && lookup && clear && free && errorFree && cancellableNew && cancel && unref; }
};

const Library &library()
{
    static Library loaded = [] {
        Library lib;
        lib.handle = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!lib.handle)
            return lib;
        lib.store = reinterpret_cast<StoreFn>(dlsym(lib.handle, "secret_password_store_sync"));
        lib.lookup = reinterpret_cast<LookupFn>(dlsym(lib.handle, "secret_password_lookup_sync"));
        lib.clear = reinterpret_cast<ClearFn>(dlsym(lib.handle, "secret_password_clear_sync"));
        lib.free = reinterpret_cast<FreeFn>(dlsym(lib.handle, "secret_password_free"));
        // GLib is libsecret's own dependency: found through its handle.
        lib.errorFree = reinterpret_cast<ErrorFreeFn>(dlsym(lib.handle, "g_error_free"));
        lib.cancellableNew = reinterpret_cast<CancellableNewFn>(dlsym(lib.handle, "g_cancellable_new"));
        lib.cancel = reinterpret_cast<CancelFn>(dlsym(lib.handle, "g_cancellable_cancel"));
        lib.unref = reinterpret_cast<UnrefFn>(dlsym(lib.handle, "g_object_unref"));
        return lib;
    }();
    return loaded;
}

const SecretSchema schema = {
    "watch.katsodi.Session",
    SECRET_SCHEMA_NONE,
    {{"channel", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"target", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
    0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

/**
 * Runs one blocking libsecret call on its own thread and waits for it, at
 * most `deadline`: then the call is cancelled through its GCancellable, so a
 * keyring that never answers (no daemon, an unlock prompt nobody can see)
 * cannot hang the app. The call passes the cancellable on to libsecret.
 */
template <typename Call>
void onWorker(Call call, std::chrono::milliseconds deadline)
{
    const Library &lib = library();
    void *cancellable = lib.cancellableNew();
    std::mutex mutex;
    std::condition_variable finished;
    bool done = false;
    std::thread worker([&] {
        call(cancellable);
        const std::lock_guard lock(mutex);
        done = true;
        finished.notify_one();
    });
    {
        std::unique_lock lock(mutex);
        if (!finished.wait_for(lock, deadline, [&] { return done; }))
            lib.cancel(cancellable);
    }
    worker.join();
    lib.unref(cancellable);
}

using namespace std::chrono_literals;
// Long enough for the desktop's unlock dialog; short for the probe.
constexpr auto callDeadline = 20s;
constexpr auto probeDeadline = 3s;

/** Whether a Secret Service answers on this session bus, checked once. */
bool serviceAnswers()
{
    static std::once_flag once;
    static bool answers = false;
    std::call_once(once, [] {
        const Library &lib = library();
        if (!lib.ok())
            return;
        onWorker([&lib](void *cancellable) {
            // A lookup of an item that does not exist: fails with an error
            // only when no service (or no session bus) is there.
            GError *error = nullptr;
            char *value = lib.lookup(&schema, cancellable, &error, "channel", "probe", "target", "probe", nullptr);
            answers = error == nullptr;
            if (value)
                lib.free(value);
            if (error)
                lib.errorFree(error);
        }, probeDeadline);
    });
    return answers;
}

} // namespace

bool CredentialStore::available() const
{
    return serviceAnswers();
}

std::optional<QString> CredentialStore::read() const
{
    if (!available())
        return std::nullopt;
    const Library &lib = library();
    const QByteArray target = m_target.toUtf8();
    const char *channel = m_target.contains(QLatin1StringView(" Dev")) ? "development" : "production";
    std::optional<QString> result;
    onWorker([&](void *cancellable) {
        GError *error = nullptr;
        char *value = lib.lookup(&schema, cancellable, &error, "channel", channel, "target", target.constData(), nullptr);
        if (value) {
            const QByteArray bytes(value);
            if (!bytes.isEmpty() && bytes.size() <= 8192)
                result = QString::fromUtf8(bytes);
            lib.free(value); // secret_password_free wipes the memory first
        }
        if (error)
            lib.errorFree(error);
    }, callDeadline);
    return result;
}

bool CredentialStore::write(const QString &secret) const
{
    QByteArray blob = secret.toUtf8();
    if (blob.isEmpty() || blob.size() > 8192 || blob.contains('\0') || !available())
        return false;
    const Library &lib = library();
    const QByteArray target = m_target.toUtf8();
    const char *channel = m_target.contains(QLatin1StringView(" Dev")) ? "development" : "production";
    bool ok = false;
    onWorker([&](void *cancellable) {
        GError *error = nullptr;
        ok = lib.store(&schema, "default", "Katsodi session", blob.constData(), cancellable, &error, "channel", channel,
                       "target", target.constData(), nullptr)
             && !error;
        if (error)
            lib.errorFree(error);
    }, callDeadline);
    blob.fill('\0');
    return ok;
}

void CredentialStore::remove() const
{
    if (!available())
        return;
    const Library &lib = library();
    const QByteArray target = m_target.toUtf8();
    const char *channel = m_target.contains(QLatin1StringView(" Dev")) ? "development" : "production";
    onWorker([&](void *cancellable) {
        GError *error = nullptr;
        lib.clear(&schema, cancellable, &error, "channel", channel, "target", target.constData(), nullptr);
        if (error)
            lib.errorFree(error);
    }, callDeadline);
}

} // namespace katsodi
