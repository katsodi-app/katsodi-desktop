#include "provider-helper/HelperPolicy.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace katsodi::helper {

bool acceptableOrigin(const QUrl &url)
{
    if (!url.isValid() || !url.path().isEmpty() || url.hasQuery() || !url.userInfo().isEmpty())
        return false;
    if (url.scheme() == QLatin1StringView("https"))
        return true;
    return url.scheme() == QLatin1StringView("http")
           && (url.host() == QLatin1StringView("127.0.0.1") || url.host() == QLatin1StringView("localhost"));
}

bool privateHost(QString host)
{
    host = host.toLower();
    if (host.endsWith(u'.'))
        host.chop(1);
    if (host.isEmpty() || host == QLatin1StringView("localhost") || host.endsWith(QLatin1StringView(".localhost"))
        || host.endsWith(QLatin1StringView(".local")) || host.endsWith(QLatin1StringView(".internal"))
        || host.endsWith(QLatin1StringView(".home.arpa")) || host.endsWith(QLatin1StringView(".lan")))
        return true;
    if (host.startsWith(u'[') || host.contains(u':'))
        return true; // IPv6 literals: refused outright
    static const QRegularExpression letters(QStringLiteral("[g-wyz]"));
    if (!host.contains(letters)) {
        // Digits, dots and hex only: an address in some notation.
        const QHostAddress address(host);
        if (address.isNull())
            return true; // decimal/hex/octal forms Chromium would accept
        const quint32 ip = address.toIPv4Address();
        const auto in = [ip](quint32 net, int bits) { return (ip >> (32 - bits)) == (net >> (32 - bits)); };
        return in(0x00000000, 8) || in(0x0A000000, 8) || in(0x7F000000, 8) || in(0xA9FE0000, 16)
               || in(0xAC100000, 12) || in(0xC0A80000, 16) || in(0x64400000, 10) || ip >= 0xE0000000;
    }
    return false;
}

bool browsable(const QUrl &url)
{
    const QString scheme = url.scheme();
    return (scheme == QLatin1StringView("https") || scheme == QLatin1StringView("http")) && url.userInfo().isEmpty()
           && !privateHost(url.host());
}

// Advertising, pop-under and scam-redirect networks the shared browser never
// loads (requests, frames and pages). Not exhaustive: the networks behind
// most pop-unders and fake "you won" pages on streaming and free sites.
bool adHost(QString host)
{
    static const char *const blocked[] = {
        // Display and programmatic advertising
        "doubleclick.net", "googlesyndication.com", "googleadservices.com", "adservice.google.com",
        "googletagservices.com", "pagead2.googlesyndication.com", "adnxs.com", "adsrvr.org",
        "amazon-adsystem.com", "criteo.com", "criteo.net", "taboola.com", "outbrain.com", "pubmatic.com",
        "rubiconproject.com", "openx.net", "casalemedia.com", "smartadserver.com", "adform.net", "moatads.com",
        "serving-sys.com", "2mdn.net", "yieldmo.com", "media.net", "zedo.com", "revcontent.com", "mgid.com",
        "adskeeper.com", "adskeeper.co.uk", "teads.tv", "sharethrough.com", "33across.com", "bidswitch.net",
        "contextweb.com", "lijit.com", "sovrn.com", "indexww.com", "adition.com", "advertising.com",
        // Pop-unders, redirects, push spam
        "popads.net", "popcash.net", "propellerads.com", "propellerclick.com", "onclickads.net", "onclkds.com",
        "onclickalgo.com", "onclickperformance.com", "adsterra.com", "adsterratech.com", "highperformanceformat.com",
        "exoclick.com", "exosrv.com", "exdynsrv.com", "juicyads.com", "trafficjunky.com", "trafficjunky.net",
        "hilltopads.net", "hilltopads.com", "clickadu.com", "adcash.com", "admaven.com", "ad-maven.com",
        "richads.com", "rollerads.com", "monetag.com", "galaksion.com", "evadav.com", "a-ads.com", "coinzilla.com",
        "bitmedia.io", "popmyads.com", "popunder.net", "realsrv.com", "tsyndicate.com", "trafficstars.com",
        "ad-center.com", "adxpansion.com", "plugrush.com", "clickaine.com", "ero-advertising.com",
        "pushwhy.com", "pushnami.com", "pushprofit.net", "notix.io", "ad.plus", "acint.net", "adsco.re",
        "dolohen.com", "whos.amung.us", "betterads.co", "zeroredirect1.com", "zeroredirect2.com",
        "syndication.realsrv.com", "go.mobisla.com", "s.pemsrv.com", "displayvertising.com",
        // Russian-language networks
        "an.yandex.ru", "yandexadexchange.net", "adfox.ru", "adfox.yandex.ru", "adriver.ru", "begun.ru",
        "ad.mail.ru", "rs.mail.ru", "adhigh.net", "buzzoola.com", "relap.io", "smi2.ru", "smi2.net",
        "24smi.org", "lentainform.com", "directadvert.ru", "marketgid.com", "tovarro.com",
        // Video adverts (VAST/VPAID pre-rolls inside film players)
        "betweendigital.com", "otm-r.com", "mediasniper.ru", "moevideo.biz", "moevideo.net", "videoroll.net",
        "adlook.me", "hybrid.ai", "getintent.com", "digitaltarget.ru", "am15.net", "adwile.com", "segmento.ru",
        "springserve.com", "spotxchange.com", "spotx.tv", "innovid.com", "tremorhub.com", "vidoomy.com",
        "aniview.com", "connatix.com", "primis.tech", "unrulymedia.com", "smartyads.com", "vi-serve.com",
        // Trackers that ride along
        "scorecardresearch.com", "quantserve.com", "adcolony.com", "applovin.com", "inmobi.com",
    };
    host = host.toLower();
    if (host.endsWith(u'.'))
        host.chop(1);
    for (const char *entry : blocked) {
        const QLatin1StringView name(entry);
        if (host == name || (host.endsWith(name) && host.size() > name.size()
                             && host.at(host.size() - name.size() - 1) == u'.'))
            return true;
    }
    return false;
}

QString jsString(const QString &value)
{
    const QByteArray array = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(array.mid(1, array.size() - 2));
}

// Service mode's page script (see the header). Runs in every frame; the top
// frame answers the helper, child frames report their video to it.
QString serviceScript()
{
    return QString::fromUtf8(R"JS((() => {
  if (window.__katsodiService) return;
  window.__katsodiService = true;
  const isTop = window.top === window;
  let video = null, events = [], child = null;
  function find() {
    let best = null, area = 0;
    for (const v of document.querySelectorAll("video")) {
      const r = v.getBoundingClientRect(), a = r.width * r.height;
      // The largest one with media; a zero-sized one still counts when alone.
      if ((best === null || a > area) && (v.readyState > 0 || v.duration > 0)) { best = v; area = a; }
    }
    return best;
  }
  function attach(v) {
    if (v === video) return;
    video = v;
    if (!v) return;
    for (const [name, ev] of [["play", "play"], ["pause", "pause"], ["ended", "ended"], ["seeked", "seek"]])
      v.addEventListener(name, () => { if (video === v) events.push(ev); });
  }
  function netflixPlayer() {
    try {
      const vp = window.netflix.appContext.state.playerApp.getAPI().videoPlayer;
      const ids = vp.getAllPlayerSessionIds();
      return ids.length ? vp.getVideoPlayerBySessionId(ids[ids.length - 1]) : null;
    } catch { return null; }
  }
  function command(op, value) {
    if (!video) return false;
    if (op === "play") { const p = video.play(); if (p && p.catch) p.catch(() => {}); }
    else if (op === "pause") video.pause();
    else if (op === "seek") {
      // Netflix stops with an error when currentTime is set; its own player seeks.
      const nf = /(^|\.)netflix\.com$/.test(location.hostname) ? netflixPlayer() : null;
      if (nf) nf.seek(Math.round(value * 1000)); else video.currentTime = value;
    } else if (op === "volume") video.volume = Math.max(0, Math.min(1, value / 100));
    // A gentle catch-up for the room's sync (not on Netflix, whose player keeps its own speed).
    else if (op === "rate" && !/(^|\.)netflix\.com$/.test(location.hostname) && isFinite(video.duration))
      video.playbackRate = Math.max(0.85, Math.min(1.15, value));
    return true;
  }
  const state = (v) => ({ playing: !v.paused && !v.ended, position: v.currentTime || 0,
                          duration: isFinite(v.duration) ? v.duration : 0 });
  setInterval(() => attach(find()), 500);
  if (!isTop) {
    setInterval(() => {
      if (video) window.top.postMessage({ katsodiFrame: Object.assign(state(video), { events: events.splice(0) }) }, "*");
    }, 500);
    window.addEventListener("message", (e) => {
      const c = e.source === window.top && e.data && e.data.katsodiCommand;
      if (c && typeof c.op === "string") command(c.op, Number(c.value) || 0);
    });
    return;
  }
  window.addEventListener("message", (e) => {
    const s = e.data && e.data.katsodiFrame;
    if (!s || typeof s !== "object") return;
    child = { source: e.source, playing: !!s.playing, position: Number(s.position) || 0,
              duration: Number(s.duration) || 0, at: Date.now() };
    if (Array.isArray(s.events))
      for (const ev of s.events.slice(0, 8))
        if (["play", "pause", "ended", "seek"].includes(ev)) events.push(ev);
  });
  const childAlive = () => child && Date.now() - child.at < 3000;
  function send(op, value) {
    if (command(op, value)) return;
    if (childAlive()) try { child.source.postMessage({ katsodiCommand: { op, value } }, "*"); } catch {}
  }
  window.katsodi = Object.freeze({
    play() { send("play", 0); },
    pause() { send("pause", 0); },
    seek(s) { s = Number(s); if (isFinite(s) && s >= 0 && s <= 172800) send("seek", s); },
    volume(v) { v = Number(v); if (isFinite(v)) send("volume", v); },
    rate(r) { r = Number(r); if (isFinite(r)) send("rate", r); },
    unload() {},
    poll() {
      const out = video ? Object.assign({ ready: true }, state(video))
        : childAlive() ? { ready: true, playing: child.playing, position: child.position, duration: child.duration }
        : { ready: false, playing: false, position: 0, duration: 0 };
      out.events = events.splice(0);
      out.error = "";
      out.url = location.href.slice(0, 2048);
      out.title = String(document.title || "").slice(0, 200);
      return JSON.stringify(out);
    },
  });
})();)JS");
}

// Player mode's frame script: runs in the embedded players' frames only
// (never the player page itself), so players without a control API (Kick,
// Google Drive, Rutube, OK, Twitch clips) can still follow the
// room. Each frame reports its largest <video> to the player page, which
// sends play, pause, seek and volume back (window.katsodi's "frame" kind).
// Videos inside open shadow roots count too. A "click to play" cover gets a
// real click from the helper when the page asks (poll's "press").
QString frameScript()
{
    return QString::fromUtf8(R"JS((() => {
  if (window.top === window || window.__katsodiFrame) return;
  window.__katsodiFrame = true;
  let video = null, events = [];
  function all(root, out, depth) {
    for (const v of root.querySelectorAll("video")) out.push(v);
    if (depth < 4) for (const el of root.querySelectorAll("*")) if (el.shadowRoot) all(el.shadowRoot, out, depth + 1);
    return out;
  }
  function find() {
    let best = null, area = 0;
    for (const v of all(document, [], 0)) {
      const r = v.getBoundingClientRect(), a = r.width * r.height;
      if ((best === null || a > area) && (v.readyState > 0 || v.duration > 0 || v.currentSrc)) { best = v; area = a; }
    }
    return best;
  }
  function attach(v) {
    if (v === video) return;
    video = v;
    if (!v) return;
    for (const [name, ev] of [["play", "play"], ["pause", "pause"], ["ended", "ended"], ["seeked", "seek"]])
      v.addEventListener(name, () => { if (video === v) events.push(ev); });
  }
  setInterval(() => {
    attach(find());
    const s = video ? { video: true, playing: !video.paused && !video.ended, position: video.currentTime || 0,
                        duration: isFinite(video.duration) ? video.duration : 0, events: events.splice(0, 8) }
                    : { video: false };
    try { window.top.postMessage({ katsodiFrame: s }, "*"); } catch {}
  }, 500);
  window.addEventListener("message", (e) => {
    const c = e.source === window.top && e.data && e.data.katsodiCommand;
    if (!c || typeof c.op !== "string") return;
    const value = Number(c.value) || 0;
    if (!video) return;
    if (c.op === "play") { const p = video.play(); if (p && p.catch) p.catch(() => {}); }
    else if (c.op === "pause") video.pause();
    else if (c.op === "seek" && isFinite(video.duration) && value >= 0 && value <= video.duration) video.currentTime = value;
    else if (c.op === "volume") { video.muted = value === 0; video.volume = Math.max(0, Math.min(1, value / 100)); }
  });
})();)JS");
}

} // namespace katsodi::helper
