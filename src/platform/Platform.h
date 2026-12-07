#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace katsodi {

/**
 * What this computer can do, for the interface (LINUX_APP_SPEC section 5.3).
 * QML never asks "which system is this?": it asks for a capability, and a
 * missing one is shown as unavailable with its reason, never faked.
 */
class Platform : public QObject {
    Q_OBJECT
    /** The provider player is an item of the scene (Linux), not a window over it (Windows). */
    Q_PROPERTY(bool playerIsSceneItem READ playerIsSceneItem CONSTANT)
    /** The share picker can list other applications' windows with live previews. */
    Q_PROPERTY(bool windowPreviews READ windowPreviews CONSTANT)
    Q_PROPERTY(bool screenPreviews READ screenPreviews CONSTANT)
    /** The picker offers a "Sound from" list of playing applications. */
    Q_PROPERTY(bool shareSoundSources READ shareSoundSources CONSTANT)
    /** A demo can carry sound at all (process loopback, PipeWire). */
    Q_PROPERTY(bool shareSoundAvailable READ shareSoundAvailable NOTIFY changed)
    /** "Show a link" finds the browser window it opened by itself. */
    Q_PROPERTY(bool linkDemoFindsWindow READ linkDemoFindsWindow CONSTANT)
    /** The window's position can be restored (Wayland: size only). */
    Q_PROPERTY(bool canPositionWindows READ canPositionWindows CONSTANT)
    /** This computer can host the shared browser. */
    Q_PROPERTY(bool browserHostAvailable READ browserHostAvailable NOTIFY changed)
    /** The app installs its own updates (Windows, AppImage); otherwise it only tells. */
    Q_PROPERTY(bool selfUpdate READ selfUpdate CONSTANT)
    /** "windows", "x11" or "wayland". */
    Q_PROPERTY(QString sessionType READ sessionType CONSTANT)
    /** "installer" (Windows), "flatpak", "appimage" or "build" (run from a build folder). */
    Q_PROPERTY(QString packageFormat READ packageFormat CONSTANT)
    /** Linux: the app may add itself to the applications menu (AppImage, build). */
    Q_PROPERTY(bool canRegisterLinks READ canRegisterLinks CONSTANT)
    Q_PROPERTY(bool linksRegistered READ linksRegistered NOTIFY changed)
public:
    explicit Platform(QObject *parent = nullptr);

    bool playerIsSceneItem() const;
    bool windowPreviews() const;
    bool screenPreviews() const { return windowPreviews(); }
    bool shareSoundSources() const;
    bool shareSoundAvailable() const { return m_shareSound; }
    bool linkDemoFindsWindow() const { return windowPreviews(); }
    bool canPositionWindows() const;
    bool browserHostAvailable() const { return m_browserHost; }
    bool selfUpdate() const;
    QString sessionType() const;
    QString packageFormat() const;
    bool canRegisterLinks() const;
    bool linksRegistered() const;

    void setShareSoundAvailable(bool on);
    void setBrowserHostAvailable(bool on);

    /**
     * A subscription service on this computer: "ok", "needsChrome" (Linux
     * without Google's Widevine module) or "unavailable" (the service refuses
     * its player here). Windows: always "ok".
     */
    Q_INVOKABLE QString serviceState(const QString &service) const;
    /** One line for bug reports: version, system, session, package. */
    Q_INVOKABLE QString details(const QString &version) const;
    /** Puts details() on the clipboard. */
    Q_INVOKABLE void copyDetails(const QString &version) const;
    /**
     * Linux (AppImage or a build): adds Katsodi to the applications menu and
     * makes it open katsodi:// links (decision A-17, key linuxRegisterLinks);
     * false when the desktop refuses. unregisterLinks() undoes it.
     */
    Q_INVOKABLE bool registerLinks();
    Q_INVOKABLE bool unregisterLinks();

    /** Where Widevine's module is, or empty (Linux: Google Chrome installs it). */
    static QString widevinePath();
    /** The service table compiled into the app (services-linux.json): name -> "cdm" | "no". */
    static QVariantMap linuxServices();

signals:
    void changed();

private:
    bool m_shareSound = false;
    bool m_browserHost = true;
};

} // namespace katsodi
