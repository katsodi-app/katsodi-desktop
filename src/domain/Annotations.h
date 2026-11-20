#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace katsodi::annotations {

/**
 * Drawing over a screen share, the website's protocol (src/lib/annotations.ts):
 * messages on the demo's data channel, topic "demo"; the author of a mark is
 * the sender's identity, never a field of the message. Coordinates are 0..1
 * of the shared picture.
 *
 * Signals: stroke {id, tool, points}, stamp {id, stamp, x, y}, text {id,
 * text, x, y}, hint {id, x, y}, pointer {x, y}, erase {ids}, clear {scope:
 * mine|all}, snapshot {marks}.
 */
inline constexpr int maxMarks = 300;

/** The message, cleaned, or an empty object when it breaks the protocol. */
QJsonObject validSignal(const QJsonObject &signal);

/**
 * Applies one valid signal from `author` to the marks. Everyone changes only
 * their own marks; "clear all" and snapshots count only from hosts or the
 * presenter (`trusted`).
 */
QJsonArray apply(const QJsonArray &marks, const QJsonObject &signal, const QString &author, bool trusted);

/** One of six colours per author, the same as on the website. */
QString authorColor(const QString &author);

} // namespace katsodi::annotations
