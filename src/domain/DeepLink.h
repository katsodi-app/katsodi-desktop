#pragma once
#include <QString>

namespace katsodi {

/**
 * A katsodi:// link (registered for the app by the installer):
 *   katsodi://room/<uuid>        open a room
 *   katsodi://invite/<code>      accept a room invitation (43-character code)
 *   katsodi://profile/<username> open a profile
 *   katsodi://fandom/<id>        open a fandom
 * Anything else is refused: `route` stays empty.
 */
struct DeepLink {
    QString route; // room | invite | profile | fandom, or empty
    QString id;
};

DeepLink parseDeepLink(const QString &text);

} // namespace katsodi
