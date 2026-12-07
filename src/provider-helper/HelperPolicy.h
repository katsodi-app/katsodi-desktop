#pragma once

#include <QString>
#include <QUrl>

// The rules every provider-player host applies, whatever engine it uses:
// the Windows helper (WebView2), the Linux in-app player and the Linux
// shared browser (Qt WebEngine). One copy, so the platforms cannot drift.

namespace katsodi::helper {

/** Longest command or event line, in bytes. */
constexpr qsizetype maxLine = 16 * 1024;

/** The API origin given to a host: https, or loopback http in development. Bare origin only. */
bool acceptableOrigin(const QUrl &url);

/**
 * Hosts a shared browser or service page must never reach: this computer
 * and its network (loopback, private, CGNAT, link-local, multicast,
 * .local/.lan/.internal names, IPv6 literals, odd numeric forms).
 */
bool privateHost(QString host);

/** An http(s) address without credentials, off this computer's network. */
bool browsable(const QUrl &url);

/** Advertising, pop-under and scam-redirect networks the shared browser never loads. */
bool adHost(QString host);

/** A JavaScript string literal (JSON-escaped). */
QString jsString(const QString &value);

/**
 * Service mode's page script: finds the page's main <video> (in a child
 * frame too, relayed by postMessage) and answers katsodi.poll()/play()/
 * pause()/seek() as the player page does. Runs in every frame.
 */
QString serviceScript();

/**
 * Player mode's frame script: runs in the embedded players' frames only, so
 * players without a control API can follow the room (window.katsodi's
 * "frame" kind on the player page drives it).
 */
QString frameScript();

} // namespace katsodi::helper
