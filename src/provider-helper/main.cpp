// katsodi-player: the provider-player helper (DESKTOP_APP_IMPLEMENTATION_PROMPT
// §19). A separate process that hosts exactly one official provider embed,
// drawn as a child window inside the client's stage.
//
// Engine: Microsoft Edge WebView2 (the runtime that ships with Windows 11),
// driven through its SDK. Qt WebEngine was tried first: its prebuilt
// binaries carry no H.264/AAC decoders, so Vimeo and SoundCloud could not
// play (measured, see docs/Features/Native Desktop Client). WebView2 has the
// codecs, is updated by Windows, and needs no browser runtime in our installer.
//
// - Started by the client only for a room whose source has an official
//   player API; it exits when its stdin closes, so it never outlives the
//   client and leaves no zombie.
// - IPC is the anonymous stdin/stdout pipe pair the client created: no
//   named endpoint another process could connect to. One JSON object per
//   line, at most 16 KiB, allow-listed commands only.
// Service mode (--mode service): a subscription service (Netflix, HBO Max,
// Prime Video, Disney+, Crunchyroll) as the top document, signed in to the
// person's own account. Its profile lives on this computer (the sign-in
// stays; Settings removes it). A document-created script finds the page's main
// <video> (in a child frame too, relayed by postMessage) and answers the same
// katsodi.poll()/play()/pause()/seek() calls as the player page, so the room
// keeps it on the shared timeline. Nothing is restreamed: everyone plays
// their own copy.
// Browser mode (--mode browser): the room's shared browser. The same
// isolation, but any http(s) site may load (never the host's own network:
// loopback, private and link-local addresses, .local names); the page is
// streamed to the client as JPEG frames (DevTools Page.startScreencast) and
// other members' clicks and keys arrive as "input" commands, dispatched
// through DevTools Input.* into this page only, with Ctrl/Alt shortcuts
// filtered (no paste of the host's clipboard, no print or save).
//
// - It receives no Katsodi token, secret or file access. The browser profile
//   lives in a temporary folder deleted on exit (provider cookies end with
//   the process); not InPrivate, which would block the shared browser's
//   blocker and embedded players' third-party cookies. Only the provider-only page of the API origin may
//   load as the top document; new windows become an "external" event the
//   client may open in the system browser; every permission is denied;
//   downloads are cancelled; plain-http requests other than the page are
//   blocked.

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <windows.h>
#include <tlhelp32.h>
#include <wrl.h>

#include <WebView2.h>
// The SDK header annotates a member with GCC's __attribute__ whenever
// __has_attribute exists, which MSVC also defines; the annotation is only
// meaningful for Chromium's own clang build.
#define __attribute__(x)
#include <WebView2EnvironmentOptions.h>
#undef __attribute__

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <set>
#include <vector>
#include <functional>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace {

// The shared browser renders off screen for everyone watching. Windows hands
// the GPU to the foreground first (a game, say), so a background page made
// frames only now and then; the browser's processes get "above normal" CPU
// and GPU priority, which needs no administrator rights.
void raisePriorities(DWORD browserProcess)
{
    using SetGpuPriority = LONG(APIENTRY *)(HANDLE, INT);
    static const auto setGpuPriority = reinterpret_cast<SetGpuPriority>(
        GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass"));
    constexpr INT aboveNormal = 3; // D3DKMT_SCHEDULINGPRIORITYCLASS_ABOVE_NORMAL
    std::set<DWORD> family{browserProcess};
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return;
    PROCESSENTRY32W entry{sizeof(entry)};
    // Children of the browser process (GPU, renderers, utilities).
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
        if (entry.th32ParentProcessID == browserProcess)
            family.insert(entry.th32ProcessID);
    CloseHandle(snapshot);
    for (DWORD id : family) {
        HANDLE process = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
        if (!process)
            continue;
        SetPriorityClass(process, ABOVE_NORMAL_PRIORITY_CLASS);
        if (setGpuPriority)
            setGpuPriority(process, aboveNormal);
        CloseHandle(process);
    }
}


constexpr qsizetype maxLine = 16 * 1024;

bool acceptableOrigin(const QUrl &url)
{
    if (!url.isValid() || !url.path().isEmpty() || url.hasQuery() || !url.userInfo().isEmpty())
        return false;
    if (url.scheme() == QLatin1StringView("https"))
        return true;
    return url.scheme() == QLatin1StringView("http")
           && (url.host() == QLatin1StringView("127.0.0.1") || url.host() == QLatin1StringView("localhost"));
}

void emitLine(const QJsonObject &event)
{
    const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

void emitError(const QString &code)
{
    emitLine({{QStringLiteral("ev"), QStringLiteral("error")}, {QStringLiteral("code"), code}});
}

/**
 * A WebView2 process failed. Only the page's own renderer or the browser
 * process ends playback; the GPU, utility and other helper processes (and a
 * frame's renderer: often a provider's ad or tracker frame) restart on their
 * own, so they are reported for diagnosis and the player goes on. A 4K
 * video can take the GPU process down once without stopping anything.
 */
void processFailed(ICoreWebView2ProcessFailedEventArgs *args)
{
    COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED;
    if (args)
        args->get_ProcessFailedKind(&kind);
    const bool fatal = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED
                       || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED
                       || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE;
    if (fatal)
        emitError(QStringLiteral("renderer"));
    else
        emitLine({{QStringLiteral("ev"), QStringLiteral("diag")}, {QStringLiteral("what"), QStringLiteral("process")},
                  {QStringLiteral("kind"), int(kind)}});
}

QString take(LPWSTR value)
{
    const QString out = value ? QString::fromWCharArray(value) : QString();
    CoTaskMemFree(value);
    return out;
}

// Reads stdin on its own thread and hands complete lines to the main thread.
class StdinReader : public QThread {
    Q_OBJECT
signals:
    void line(const QByteArray &line);
    void closed();

protected:
    void run() override
    {
        std::string buffer;
        char chunk[4096];
        DWORD got = 0;
        while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), chunk, sizeof chunk, &got, nullptr) && got > 0) {
            buffer.append(chunk, got);
            size_t end;
            while ((end = buffer.find('\n')) != std::string::npos) {
                if (end <= size_t(maxLine))
                    emit line(QByteArray(buffer.data(), qsizetype(end)));
                buffer.erase(0, end + 1);
            }
            if (buffer.size() > size_t(maxLine))
                buffer.clear(); // an over-long line is dropped, never executed
        }
        emit closed();
    }
};

LRESULT CALLBACK hostProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_ERASEBKGND) {
        RECT rect;
        GetClientRect(window, &rect);
        FillRect(HDC(w), &rect, HBRUSH(GetStockObject(BLACK_BRUSH)));
        return 1;
    }
    return DefWindowProcW(window, message, w, l);
}

// Hosts a shared browser must never reach: this computer and its network.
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

// Service mode's page script (see the header). Runs in every frame; the top
// frame answers the helper, child frames report their video to it.
const wchar_t *const serviceScript = LR"JS((() => {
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
})();)JS";

// Player mode's frame script: runs in the embedded players' frames only
// (never the player page itself), so players without a control API (Kick,
// Google Drive, Rutube, OK, Twitch clips) can still follow the
// room. Each frame reports its largest <video> to the player page, which
// sends play, pause, seek and volume back (window.katsodi's "frame" kind).
// Videos inside open shadow roots count too. A "click to play" cover gets a
// real click from the helper when the page asks (poll's "press").
const wchar_t *const frameScript = LR"JS((() => {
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
})();)JS";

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

struct Player {
    HWND parent = nullptr;
    HWND host = nullptr;
    QUrl page;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller; // the active tab's
    ComPtr<ICoreWebView2> view;
    bool pageReady = false;
    // Shared-browser tabs: each its own page in the same window; only the
    // active one is visible, cast and driven. A page opened by a click goes
    // to a new tab, so an advert cannot take the page being watched away.
    struct Tab {
        int id = 0;
        ComPtr<ICoreWebView2Controller> controller;
        ComPtr<ICoreWebView2> view;
    };
    std::vector<Tab> tabs;
    int activeTab = 0, nextTabId = 1;
    static constexpr int maxTabs = 8;
    ComPtr<ICoreWebView2ControllerOptions> tabOptions;

    // uBlock Origin Lite from <app>/extensions/ubolite, added to this
    // (throwaway) profile before the first page loads. Without it the
    // built-in list still applies; either way `then` runs once.
    // The browser writes its indexed rule lists into an unpacked extension's
    // own folder (_metadata), which fails under Program Files (read only for
    // the user): the blocker then never loads. So it runs from a per-user
    // copy, made once per version (%LOCALAPPDATA%\Katsodi\extensions).
    static QString writableExtension(const QString &shipped)
    {
        const QString local = qEnvironmentVariable("LOCALAPPDATA");
        QFile manifestFile(shipped + QStringLiteral("/manifest.json"));
        if (local.isEmpty() || !manifestFile.open(QIODevice::ReadOnly))
            return shipped;
        const QByteArray manifest = manifestFile.readAll();
        QString version = QJsonDocument::fromJson(manifest).object().value(QLatin1StringView("version")).toString();
        version.remove(QRegularExpression(QStringLiteral("[^0-9A-Za-z._-]")));
        if (version.isEmpty())
            return shipped;
        // The version and the manifest (its lists on by default) name the copy.
        version += u'-' + QString::fromLatin1(QCryptographicHash::hash(manifest, QCryptographicHash::Sha256).toHex().left(10));
        const QDir root(QDir(local).filePath(QStringLiteral("Katsodi/extensions")));
        const QString target = root.filePath(QStringLiteral("ubolite-") + version);
        const QString marker = target + QStringLiteral("/.katsodi-complete");
        if (QFileInfo::exists(marker))
            return target;
        // Copied under a private name, then renamed: a second helper starting
        // at the same time never sees half a copy.
        const QString partial = target + QStringLiteral(".part-") + QString::number(QCoreApplication::applicationPid());
        QDir(partial).removeRecursively();
        bool ok = QDir().mkpath(partial);
        QDirIterator files(shipped, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (ok && files.hasNext()) {
            const QString from = files.next();
            const QString relative = QDir(shipped).relativeFilePath(from);
            if (relative.startsWith(QLatin1StringView("_metadata")))
                continue; // the browser's own, written on load
            const QString to = partial + u'/' + relative;
            ok = QDir().mkpath(QFileInfo(to).absolutePath()) && QFile::copy(from, to);
        }
        if (ok) {
            QFile done(partial + QStringLiteral("/.katsodi-complete"));
            ok = done.open(QIODevice::WriteOnly);
        }
        if (ok && !QFileInfo::exists(marker)) {
            QDir(target).removeRecursively();
            ok = QDir().rename(partial, target);
        }
        QDir(partial).removeRecursively();
        if (!QFileInfo::exists(marker))
            return shipped;
        // Older versions' copies go.
        for (const QFileInfo &old : root.entryInfoList({QStringLiteral("ubolite-*")}, QDir::Dirs | QDir::NoDotAndDotDot))
            if (old.absoluteFilePath() != QFileInfo(target).absoluteFilePath() && !old.fileName().contains(QLatin1StringView(".part-")))
                QDir(old.absoluteFilePath()).removeRecursively();
        return target;
    }

    void loadBlocker(std::function<void()> then)
    {
        const QString shipped = QCoreApplication::applicationDirPath() + QStringLiteral("/extensions/ubolite");
        const QString folder = QFileInfo::exists(shipped + QStringLiteral("/manifest.json")) ? writableExtension(shipped) : shipped;
        ComPtr<ICoreWebView2_13> view13;
        ComPtr<ICoreWebView2Profile> profile;
        ComPtr<ICoreWebView2Profile7> profile7;
        if (!QFileInfo::exists(folder + QStringLiteral("/manifest.json")) || FAILED(view.As(&view13))
            || FAILED(view13->get_Profile(&profile)) || FAILED(profile.As(&profile7))) {
            emitLine({{"ev", "blocker"}, {"ok", false}, {"reason", "absent"}});
            then();
            return;
        }
        auto finished = std::make_shared<bool>(false);
        auto done = [then, finished]() {
            if (!std::exchange(*finished, true))
                then();
        };
        // Never keep the page waiting on the blocker.
        QTimer::singleShot(8000, [done]() { done(); });
        const HRESULT started = profile7->AddBrowserExtension(
            reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(folder).utf16()),
            Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler>(
                [done](HRESULT result, ICoreWebView2BrowserExtension *extension) -> HRESULT {
                LPWSTR name = nullptr;
                if (SUCCEEDED(result) && extension)
                    extension->get_Name(&name);
                emitLine({{"ev", "blocker"}, {"ok", SUCCEEDED(result) && extension != nullptr},
                          {"name", take(name).left(80)}, {"code", qint64(result)}});
                done();
                return S_OK;
            }).Get());
        if (FAILED(started)) {
            emitLine({{"ev", "blocker"}, {"ok", false}, {"code", qint64(started)}});
            done();
        }
    }

    void reportTabs()
    {
        QJsonArray list;
        for (const Tab &tab : tabs) {
            LPWSTR source = nullptr, title = nullptr;
            tab.view->get_Source(&source);
            tab.view->get_DocumentTitle(&title);
            list.append(QJsonObject{{"id", tab.id}, {"url", take(source).left(2048)}, {"title", take(title).left(200)},
                                    {"active", tab.id == activeTab}});
        }
        emitLine({{"ev", "tabs"}, {"tabs", list}});
    }

    void selectTab(int id)
    {
        const auto found = std::find_if(tabs.begin(), tabs.end(), [id](const Tab &tab) { return tab.id == id; });
        if (found == tabs.end() || id == activeTab)
            return;
        cdp(QStringLiteral("Page.stopScreencast"));
        if (controller)
            controller->put_IsVisible(FALSE);
        activeTab = found->id;
        controller = found->controller;
        view = found->view;
        sinceFrame.invalidate();
        applyFixedViewport();
        startScreencast();
        reportNav();
        reportTabs();
    }

    void closeTab(int id)
    {
        if (tabs.size() <= 1)
            return; // the shared browser always has a page
        const auto found = std::find_if(tabs.begin(), tabs.end(), [id](const Tab &tab) { return tab.id == id; });
        if (found == tabs.end())
            return;
        const bool wasActive = found->id == activeTab;
        const std::size_t index = std::size_t(found - tabs.begin());
        ComPtr<ICoreWebView2Controller> closing = found->controller;
        tabs.erase(found);
        if (wasActive) {
            activeTab = 0;
            controller.Reset();
            view.Reset();
            selectTab(tabs[(std::min)(index, tabs.size() - 1)].id);
        }
        closing->Close();
        reportTabs();
    }

    void openTab(const QString &address)
    {
        if (tabs.size() >= std::size_t(maxTabs) || !environment)
            return;
        QUrl url = QUrl::fromUserInput(address.trimmed());
        if (address.trimmed().isEmpty())
            url = QUrl(QStringLiteral("about:blank"));
        else if (!browsable(url) || adHost(url.host()))
            return;
        const QString target = url.toString();
        ComPtr<ICoreWebView2Environment10> environment10;
        auto done = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [this, target](HRESULT result, ICoreWebView2Controller *created) -> HRESULT {
            if (FAILED(result) || !created)
                return S_OK;
            Tab tab;
            tab.id = nextTabId++;
            tab.controller = created;
            created->get_CoreWebView2(&tab.view);
            ComPtr<ICoreWebView2Controller2> controller2;
            if (SUCCEEDED(tab.controller.As(&controller2)))
                controller2->put_DefaultBackgroundColor({255, 255, 255, 255});
            tabs.push_back(tab);
            // Handlers are registered for the new page while it is the
            // current one, then it becomes the active tab.
            cdp(QStringLiteral("Page.stopScreencast"));
            if (controller)
                controller->put_IsVisible(FALSE);
            activeTab = tab.id;
            controller = tab.controller;
            view = tab.view;
            sinceFrame.invalidate();
            configure();
            applyFixedViewport();
            view->Navigate(reinterpret_cast<LPCWSTR>(target.utf16()));
            reportTabs();
            return S_OK;
        });
        if (SUCCEEDED(environment.As(&environment10)) && tabOptions)
            environment10->CreateCoreWebView2ControllerWithOptions(host, tabOptions.Get(), done.Get());
        else
            environment->CreateCoreWebView2Controller(host, done.Get());
    }
    bool visible = false;
    QJsonObject pendingLoad;
    QString lastState;
    RECT bounds{0, 0, 1, 1};
    int cornerRadius = 0; // physical pixels; the window is clipped to a rounded rectangle
    // Browser mode.
    bool browser = false;
    bool background = false; // --mode music: plays audio while kept off screen
    bool service = false; // --mode service: a subscription service as the top document
    qint64 serviceGeneration = 0;
    double cssWidth = 0, cssHeight = 0;
    int frameInterval = 33; // ms between screencast frames (30 fps)
    int maxWidth = 1920, maxHeight = 1080;
    // The page renders off screen at exactly maxWidth x maxHeight (1:1
    // pixels), whatever the host's stage size: everyone, the host included,
    // sees the screencast of that fixed 16:9 viewport.
    bool fixedViewport = false;
    void applyFixedViewport()
    {
        if (!fixedViewport)
            return;
        bounds = {0, 0, LONG(maxWidth), LONG(maxHeight)};
        visible = false;
        if (controller) {
            ComPtr<ICoreWebView2Controller3> controller3;
            if (SUCCEEDED(controller.As(&controller3))) {
                controller3->put_ShouldDetectMonitorScaleChanges(FALSE);
                controller3->put_RasterizationScale(1.0);
            }
            if (host)
                MoveWindow(host, -30000, -30000, maxWidth, maxHeight, FALSE);
            RECT inner{0, 0, LONG(maxWidth), LONG(maxHeight)};
            controller->put_Bounds(inner);
            controller->put_IsVisible(TRUE);
        }
    }
    QElapsedTimer sinceFrame;
    QJsonObject lastNav;
    QString pendingUrl; // a navigation asked for before the view existed

    void cdp(const QString &method, const QJsonObject &params = {})
    {
        if (!view)
            return;
        const QByteArray json = QJsonDocument(params).toJson(QJsonDocument::Compact);
        view->CallDevToolsProtocolMethod(reinterpret_cast<LPCWSTR>(method.utf16()),
                                         reinterpret_cast<LPCWSTR>(QString::fromUtf8(json).utf16()), nullptr);
    }

    void startScreencast()
    {
        // The page never has real window focus (it renders off screen):
        // it behaves as focused, so keys from the room reach its fields.
        cdp(QStringLiteral("Emulation.setFocusEmulationEnabled"), {{"enabled", true}});
        cdp(QStringLiteral("Page.bringToFront"));
        cdp(QStringLiteral("Page.stopScreencast"));
        // Quality 60: the frame is re-encoded for the room anyway, and a
        // smaller JPEG is cheaper to make, carry and decode (more fps).
        cdp(QStringLiteral("Page.startScreencast"),
            {{"format", "jpeg"}, {"quality", 60}, {"maxWidth", maxWidth}, {"maxHeight", maxHeight}, {"everyNthFrame", 1}});
    }

    void navigate(const QString &input)
    {
        QUrl url = QUrl::fromUserInput(input.trimmed());
        if (input.size() > 2048 || !browsable(url))
            return;
        if (!view) {
            pendingUrl = url.toString();
            return;
        }
        view->Navigate(reinterpret_cast<LPCWSTR>(url.toString().utf16()));
    }

    void reportNav()
    {
        if (!view)
            return;
        LPWSTR source = nullptr, title = nullptr;
        view->get_Source(&source);
        view->get_DocumentTitle(&title);
        BOOL back = FALSE, forward = FALSE;
        view->get_CanGoBack(&back);
        view->get_CanGoForward(&forward);
        const QJsonObject nav{{"ev", "nav"}, {"url", take(source).left(2048)}, {"title", take(title).left(200)},
                              {"canBack", bool(back)}, {"canForward", bool(forward)}};
        if (nav != lastNav) {
            lastNav = nav;
            emitLine(nav);
        }
    }

    // A member's click or key, already allowed by the client; validated again.
    void input(const QJsonObject &command)
    {
        if (cssWidth <= 0 || cssHeight <= 0)
            return;
        const QString type = command.value(QLatin1StringView("type")).toString();
        const QString action = command.value(QLatin1StringView("action")).toString();
        if (type == QLatin1StringView("mouse")) {
            const double x = command.value(QLatin1StringView("x")).toDouble(-1);
            const double y = command.value(QLatin1StringView("y")).toDouble(-1);
            if (x < 0 || x > 1 || y < 0 || y > 1)
                return;
            static const QHash<QString, QString> actions{{"move", "mouseMoved"}, {"down", "mousePressed"},
                                                         {"up", "mouseReleased"}, {"wheel", "mouseWheel"}};
            static const QStringList buttons{"none", "left", "middle", "right"};
            if (!actions.contains(action))
                return;
            QString button = command.value(QLatin1StringView("button")).toString(QStringLiteral("none"));
            if (!buttons.contains(button))
                button = QStringLiteral("none");
            QJsonObject params{{"type", actions.value(action)}, {"x", x * cssWidth}, {"y", y * cssHeight},
                               {"button", action == QLatin1StringView("move") || action == QLatin1StringView("wheel")
                                              ? QStringLiteral("none") : button},
                               {"clickCount", qBound(1, command.value(QLatin1StringView("clicks")).toInt(1), 3)}};
            if (action == QLatin1StringView("wheel")) {
                params.insert("deltaX", qBound(-2000.0, command.value(QLatin1StringView("dx")).toDouble(), 2000.0));
                params.insert("deltaY", qBound(-2000.0, command.value(QLatin1StringView("dy")).toDouble(), 2000.0));
            }
            cdp(QStringLiteral("Input.dispatchMouseEvent"), params);
        } else if (type == QLatin1StringView("key")) {
            const QString key = command.value(QLatin1StringView("key")).toString().left(24);
            const QString code = command.value(QLatin1StringView("code")).toString().left(32);
            const int vk = command.value(QLatin1StringView("vk")).toInt();
            const int modifiers = command.value(QLatin1StringView("modifiers")).toInt() & 0xF;
            const QString text = command.value(QLatin1StringView("text")).toString().left(4);
            if (key.isEmpty() || vk < 0 || vk > 255 || (action != QLatin1StringView("down") && action != QLatin1StringView("up")))
                return;
            // Alt and Meta never; Ctrl only for editing within the page
            // (select all, undo, redo, word moves). Paste (host clipboard),
            // print, save and the like are dropped.
            if (modifiers & (1 | 4))
                return;
            if (modifiers & 2) {
                static const QStringList allowed{"a", "z", "y", "ArrowLeft", "ArrowRight", "Backspace", "Delete"};
                if (!allowed.contains(key, Qt::CaseInsensitive))
                    return;
            }
            const bool printable = !text.isEmpty() && !(modifiers & 2) && text.at(0).isPrint();
            QJsonObject params{{"type", action == QLatin1StringView("up") ? "keyUp" : (printable ? "keyDown" : "rawKeyDown")},
                               {"key", key}, {"code", code}, {"windowsVirtualKeyCode", vk},
                               {"nativeVirtualKeyCode", vk}, {"modifiers", modifiers}};
            if (printable && action == QLatin1StringView("down"))
                params.insert("text", text);
            cdp(QStringLiteral("Input.dispatchKeyEvent"), params);
        } else if (type == QLatin1StringView("text")) {
            const QString text = command.value(QLatin1StringView("text")).toString();
            if (!text.isEmpty() && text.size() <= 64)
                cdp(QStringLiteral("Input.insertText"), {{"text", text}});
        }
    }

    bool isPage(const QString &uri) const
    {
        return QUrl(uri).adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment) == page;
    }

    void run(const QString &script, std::function<void(const QString &)> done = {})
    {
        if (!view)
            return;
        view->ExecuteScript(reinterpret_cast<LPCWSTR>(script.utf16()),
                            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                                [done](HRESULT result, LPCWSTR json) -> HRESULT {
            if (done && SUCCEEDED(result) && json)
                done(QString::fromWCharArray(json));
            return S_OK;
        }).Get());
    }

    void load(const QJsonObject &command)
    {
        const QString kind = command.value(QLatin1StringView("kind")).toString();
        const QString source = command.value(QLatin1StringView("source")).toString();
        if (service) {
            const QUrl url(source, QUrl::StrictMode);
            if (kind != QLatin1StringView("service") || source.size() > 2048 || url.scheme() != QLatin1StringView("https")
                || !browsable(url) || !view)
                return;
            serviceGeneration = qint64(command.value(QLatin1StringView("generation")).toDouble());
            LPWSTR current = nullptr;
            view->get_Source(&current);
            // Already there (the host chose what they were watching): no reload.
            if (QUrl(take(current)).adjusted(QUrl::RemoveFragment) != url.adjusted(QUrl::RemoveFragment))
                view->Navigate(reinterpret_cast<LPCWSTR>(url.toString().utf16()));
            return;
        }
        static const QStringList kinds{QStringLiteral("youtube"), QStringLiteral("vimeo"), QStringLiteral("soundcloud"),
                                        QStringLiteral("spotify"), QStringLiteral("embed"),
                                        QStringLiteral("vk"), QStringLiteral("twitch"), QStringLiteral("frame"),
                                        QStringLiteral("page"), QStringLiteral("stream"), QStringLiteral("tiktok")};
        if (!kinds.contains(kind) || source.size() > 2048)
            return;
        run(QStringLiteral("katsodi.load(%1, %2, %3, %4)")
                .arg(qint64(command.value(QLatin1StringView("generation")).toDouble()))
                .arg(jsString(kind), jsString(source),
                     command.value(QLatin1StringView("controls")).toBool() ? QStringLiteral("true") : QStringLiteral("false")));
    }

    void applyBounds()
    {
        if (!host || (browser && !visible))
            return;
        MoveWindow(host, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top, TRUE);
        // Rounded corners like the frame drawn around it (children are clipped too).
        // The system owns the region after SetWindowRgn; null removes it.
        const int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
        SetWindowRgn(host, cornerRadius > 0 ? CreateRoundRectRgn(0, 0, w + 1, h + 1, 2 * cornerRadius, 2 * cornerRadius) : nullptr, TRUE);
        if (controller) {
            RECT inner{0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top};
            controller->put_Bounds(inner);
        }
    }

    void applyVisible()
    {
        if (browser) {
            if (!host)
                return;
            ShowWindow(host, SW_SHOWNA);
            if (!visible)
                MoveWindow(host, -30000, -30000, bounds.right - bounds.left, bounds.bottom - bounds.top, FALSE);
            else
                applyBounds();
            if (controller)
                controller->put_IsVisible(TRUE);
            return;
        }
        if (host)
            ShowWindow(host, visible ? SW_SHOWNA : SW_HIDE);
        if (controller)
            controller->put_IsVisible(visible ? TRUE : FALSE);
    }

    void configure()
    {
        ComPtr<ICoreWebView2Settings> settings;
        view->get_Settings(&settings);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        settings->put_IsWebMessageEnabled(FALSE);
        settings->put_IsBuiltInErrorPageEnabled(FALSE);
        ComPtr<ICoreWebView2Settings3> settings3;
        if (SUCCEEDED(settings.As(&settings3)))
            settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        ComPtr<ICoreWebView2Settings4> settings4;
        if (SUCCEEDED(settings.As(&settings4))) {
            settings4->put_IsPasswordAutosaveEnabled(FALSE);
            settings4->put_IsGeneralAutofillEnabled(FALSE);
        }

        EventRegistrationToken token;
        if (browser) {
            configureBrowser();
            return;
        }
        if (service) {
            configureService();
            return;
        }
        // The embedded players' frames report their <video> (players without an API).
        view->AddScriptToExecuteOnDocumentCreated(frameScript, nullptr);
        // Only the provider-only page may be the top document.
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            if (!isPage(take(uri)))
                args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
        view->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            const QString scheme = QUrl(take(uri)).scheme();
            if (scheme != QLatin1StringView("https") && scheme != QLatin1StringView("about"))
                args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
        // A provider's own full-screen button: the app shows its full screen
        // instead (the video already fills this window, which follows it).
        view->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
            [](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
            BOOL full = FALSE;
            sender->get_ContainsFullScreenElement(&full);
            emitLine({{"ev", "fullscreen"}, {"value", bool(full)}});
            return S_OK;
        }).Get(), &token);
        view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) -> HRESULT {
            BOOL ok = FALSE;
            args->get_IsSuccess(&ok);
            if (!ok) {
                // A navigation the guard above refused (a provider's frame trying
                // to take the top document) also ends here, unsuccessful, while
                // the player page stays loaded and playing: not a failure.
                COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
                args->get_WebErrorStatus(&status);
                if (status == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED && pageReady) {
                    emitLine({{"ev", "diag"}, {"what", "navigation"}, {"status", int(status)}});
                    return S_OK;
                }
                pageReady = false;
                emitError(QStringLiteral("page"));
                return S_OK;
            }
            pageReady = true;
            emitLine({{QStringLiteral("ev"), QStringLiteral("page")}});
            if (!pendingLoad.isEmpty()) {
                load(pendingLoad);
                pendingLoad = {};
            }
            return S_OK;
        }).Get(), &token);
        // "Watch on YouTube" and similar: the client decides, in the system browser.
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
            args->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            BOOL user = FALSE;
            args->get_IsUserInitiated(&user);
            const QUrl url(take(uri));
            if (user && url.scheme() == QLatin1StringView("https") && url.toString().size() <= 2048)
                emitLine({{QStringLiteral("ev"), QStringLiteral("external")}, {QStringLiteral("url"), url.toString()}});
            return S_OK;
        }).Get(), &token);
        view->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) -> HRESULT {
            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
            return S_OK;
        }).Get(), &token);
        view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
            processFailed(args);
            return S_OK;
        }).Get(), &token);
        ComPtr<ICoreWebView2_4> view4;
        if (SUCCEEDED(view.As(&view4)))
            view4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
                [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
                args->put_Cancel(TRUE);
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(), &token);
        // Plain http is blocked except the loopback player page in development.
        view->AddWebResourceRequestedFilter(L"http://*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) -> HRESULT {
            ComPtr<ICoreWebView2WebResourceRequest> request;
            args->get_Request(&request);
            LPWSTR uri = nullptr;
            request->get_Uri(&uri);
            if (isPage(take(uri)))
                return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> response;
            environment->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", &response);
            args->put_Response(response.Get());
            return S_OK;
        }).Get(), &token);
    }

    void configureService()
    {
        EventRegistrationToken token;
        view->AddScriptToExecuteOnDocumentCreated(serviceScript, nullptr);
        // Any public https page may be the top document (the services sign in
        // through their own and partner domains); never this computer's network.
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            const QUrl url(take(uri));
            if (url.scheme() != QLatin1StringView("https") || !browsable(url))
                args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
        view->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            const QUrl url(take(uri));
            const QString scheme = url.scheme();
            if (!((scheme == QLatin1StringView("https") && browsable(url)) || scheme == QLatin1StringView("about")
                  || scheme == QLatin1StringView("data") || scheme == QLatin1StringView("blob")))
                args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
        // Sign-in and "open in a new window" links stay in this view.
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
            args->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            BOOL user = FALSE;
            args->get_IsUserInitiated(&user);
            const QUrl url(take(uri));
            if (user && url.scheme() == QLatin1StringView("https") && browsable(url) && url.toString().size() <= 2048)
                view->Navigate(reinterpret_cast<LPCWSTR>(url.toString().utf16()));
            return S_OK;
        }).Get(), &token);
        view->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
            [](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
            BOOL full = FALSE;
            sender->get_ContainsFullScreenElement(&full);
            emitLine({{"ev", "fullscreen"}, {"value", bool(full)}});
            return S_OK;
        }).Get(), &token);
        view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *) -> HRESULT {
            pageReady = true;
            emitLine({{QStringLiteral("ev"), QStringLiteral("page")}});
            return S_OK;
        }).Get(), &token);
        view->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) -> HRESULT {
            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
            return S_OK;
        }).Get(), &token);
        view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
            processFailed(args);
            return S_OK;
        }).Get(), &token);
        ComPtr<ICoreWebView2_4> view4;
        if (SUCCEEDED(view.As(&view4)))
            view4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
                [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
                args->put_Cancel(TRUE);
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(), &token);
        // Requests to this computer's network are refused (only those are
        // filtered, so the video's own requests are not slowed down).
        for (const wchar_t *filter : {L"http://*", L"*://localhost*", L"*://127.*", L"*://10.*", L"*://192.168.*",
                                      L"*://172.*", L"*://169.254.*", L"*://[*", L"*.local/*", L"*.lan/*", L"*.internal/*"})
            view->AddWebResourceRequestedFilter(filter, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) -> HRESULT {
            ComPtr<ICoreWebView2WebResourceRequest> request;
            args->get_Request(&request);
            LPWSTR uri = nullptr;
            request->get_Uri(&uri);
            const QUrl url(take(uri));
            if (url.scheme() == QLatin1StringView("https") && !privateHost(url.host()))
                return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> response;
            environment->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", &response);
            args->put_Response(response.Get());
            return S_OK;
        }).Get(), &token);
    }

    void configureBrowser()
    {
        EventRegistrationToken token;
        auto refuse = [](ICoreWebView2NavigationStartingEventArgs *args) {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            const QUrl url(take(uri));
            if ((!browsable(url) && url.toString() != QLatin1StringView("about:blank")) || adHost(url.host()))
                args->put_Cancel(TRUE);
        };
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [refuse](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            refuse(args);
            return S_OK;
        }).Get(), &token);
        view->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            const QUrl url(take(uri));
            const QString scheme = url.scheme();
            if (!(browsable(url) || scheme == QLatin1StringView("about") || scheme == QLatin1StringView("data")
                  || scheme == QLatin1StringView("blob"))
                || adHost(url.host()))
                args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
        // A window opened by a click becomes a new tab; one opened without a
        // click (pop-unders, redirect chains) is dropped.
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
            args->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            BOOL user = FALSE;
            args->get_IsUserInitiated(&user);
            const QString address = take(uri);
            if (user)
                openTab(address);
            return S_OK;
        }).Get(), &token);
        view->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) -> HRESULT {
            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
            return S_OK;
        }).Get(), &token);
        view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
            processFailed(args);
            return S_OK;
        }).Get(), &token);
        ComPtr<ICoreWebView2_4> view4;
        if (SUCCEEDED(view.As(&view4)))
            view4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
                [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
                args->put_Cancel(TRUE);
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(), &token);
        // Every request is checked against this computer's own network.
        view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) -> HRESULT {
            ComPtr<ICoreWebView2WebResourceRequest> request;
            args->get_Request(&request);
            LPWSTR uri = nullptr;
            request->get_Uri(&uri);
            const QUrl url(take(uri));
            const QString scheme = url.scheme();
            if ((scheme == QLatin1StringView("http") || scheme == QLatin1StringView("https")
                 || scheme == QLatin1StringView("ws") || scheme == QLatin1StringView("wss"))
                && !privateHost(url.host()) && !adHost(url.host()))
                return S_OK;
            if (scheme == QLatin1StringView("data") || scheme == QLatin1StringView("blob"))
                return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> response;
            environment->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", &response);
            args->put_Response(response.Get());
            return S_OK;
        }).Get(), &token);
        auto nav = [this](ICoreWebView2 *sender) {
            if (sender == view.Get())
                reportNav();
            reportTabs();
        };
        view->add_SourceChanged(Callback<ICoreWebView2SourceChangedEventHandler>(
            [nav](ICoreWebView2 *sender, ICoreWebView2SourceChangedEventArgs *) -> HRESULT { nav(sender); return S_OK; }).Get(), &token);
        view->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>(
            [nav](ICoreWebView2 *sender, IUnknown *) -> HRESULT { nav(sender); return S_OK; }).Get(), &token);
        view->add_DocumentTitleChanged(Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
            [nav](ICoreWebView2 *sender, IUnknown *) -> HRESULT { nav(sender); return S_OK; }).Get(), &token);
        view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this, nav](ICoreWebView2 *sender, ICoreWebView2NavigationCompletedEventArgs *) -> HRESULT {
            pageReady = true;
            nav(sender);
            return S_OK;
        }).Get(), &token);

        // The page as JPEG frames, one in flight; the ack is delayed to cap the rate.
        ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> receiver;
        view->GetDevToolsProtocolEventReceiver(L"Page.screencastFrame", &receiver);
        if (receiver)
            receiver->add_DevToolsProtocolEventReceived(Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
                [this](ICoreWebView2 *sender, ICoreWebView2DevToolsProtocolEventReceivedEventArgs *args) -> HRESULT {
                LPWSTR json = nullptr;
                args->get_ParameterObjectAsJson(&json);
                // A frame is ~0.3 MB of base64: cut it out as is instead of
                // parsing and re-serialising it (both cost CPU every frame);
                // only the small rest is parsed as JSON.
                QString text = take(json);
                QByteArray data;
                static const QString dataKey = QStringLiteral("\"data\":\"");
                if (const qsizetype start = text.indexOf(dataKey); start >= 0) {
                    const qsizetype from = start + dataKey.size();
                    const qsizetype end = text.indexOf(QLatin1Char('"'), from);
                    if (end > from) {
                        data = QStringView(text).mid(from, end - from).toLatin1();
                        text.remove(start, end + 1 - start);
                        text.replace(QStringLiteral(",,"), QStringLiteral(","))
                            .replace(QStringLiteral("{,"), QStringLiteral("{"))
                            .replace(QStringLiteral(",}"), QStringLiteral("}"));
                    }
                }
                const QJsonObject frame = QJsonDocument::fromJson(text.toUtf8()).object();
                const int session = frame.value(QLatin1StringView("sessionId")).toInt();
                if (sender != view.Get()) {
                    // A tab that was just left: let it go, show nothing.
                    sender->CallDevToolsProtocolMethod(L"Page.screencastFrameAck",
                        reinterpret_cast<LPCWSTR>(QStringLiteral("{\"sessionId\":%1}").arg(session).utf16()), nullptr);
                    return S_OK;
                }
                const QJsonObject meta = frame.value(QLatin1StringView("metadata")).toObject();
                cssWidth = meta.value(QLatin1StringView("deviceWidth")).toDouble();
                cssHeight = meta.value(QLatin1StringView("deviceHeight")).toDouble();
                // Base64 needs no JSON escaping; anything else is not a frame.
                static const std::array<bool, 256> base64Char = [] {
                    std::array<bool, 256> table{};
                    for (const char c : QByteArrayView("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/="))
                        table[uchar(c)] = true;
                    return table;
                }();
                const bool clean = !data.isEmpty() && data.size() < 8 * 1024 * 1024
                    && std::all_of(data.cbegin(), data.cend(), [](char c) { return base64Char[uchar(c)]; });
                if (clean) {
                    static const QByteArray head = R"({"ev":"frame","jpeg":")";
                    std::fwrite(head.constData(), 1, size_t(head.size()), stdout);
                    std::fwrite(data.constData(), 1, size_t(data.size()), stdout);
                    std::fwrite("\"}\n", 1, 3, stdout);
                    std::fflush(stdout);
                }
                const qint64 wait = sinceFrame.isValid() ? qMax<qint64>(0, frameInterval - sinceFrame.elapsed()) : 0;
                sinceFrame.start();
                QTimer::singleShot(int(wait), [this, session] {
                    cdp(QStringLiteral("Page.screencastFrameAck"), {{"sessionId", session}});
                });
                return S_OK;
            }).Get(), &token);
        cdp(QStringLiteral("Page.enable"));
        startScreencast();
    }
};

} // namespace

int main(int argc, char *argv[])
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("katsodi-player"));

    Player player;
    QUrl origin;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); i += 2) {
        if (args[i] == QLatin1StringView("--origin"))
            origin = QUrl(args[i + 1]);
        else if (args[i] == QLatin1StringView("--parent"))
            player.parent = HWND(quintptr(args[i + 1].toULongLong()));
        else if (args[i] == QLatin1StringView("--mode"))
        {
            player.browser = args[i + 1] == QLatin1StringView("browser");
            player.background = args[i + 1] == QLatin1StringView("music");
            player.service = args[i + 1] == QLatin1StringView("service");
        }
    }
    if (!acceptableOrigin(origin) || !player.parent || !IsWindow(player.parent)) {
        std::fputs("katsodi-player: --origin <https or loopback origin> --parent <window> required\n", stderr);
        return 2;
    }
    player.page = origin;
    player.page.setPath(QStringLiteral("/api/native/v1/player"));

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 3;

    WNDCLASSW type{};
    type.lpfnWndProc = hostProc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"KatsodiPlayerHost";
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&type);
    // No WM_PARENTNOTIFY: the parent lives in another process and may be
    // waiting for this one to exit; a synchronous notification would deadlock.
    player.host = CreateWindowExW(WS_EX_NOPARENTNOTIFY, type.lpszClassName, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                  0, 0, 1, 1, player.parent, nullptr, type.hInstance, nullptr);
    if (!player.host) {
        emitError(QStringLiteral("parent"));
        return 3;
    }

    // A throwaway folder: nothing of the provider's session survives the
    // process. Service mode keeps one folder: the person's own sign-ins
    // (Netflix and the like) stay on this computer until Settings removes them.
    const bool keepProfile = player.service;
    const QString accounts = QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(QStringLiteral("Katsodi/accounts"));
    const QString dataFolder = keepProfile && !qEnvironmentVariable("LOCALAPPDATA").isEmpty()
        ? accounts
        : QDir::tempPath() + QStringLiteral("/katsodi-player-%1").arg(GetCurrentProcessId());
    // Profiles of helpers that were killed (not closed) are swept here.
    for (const QFileInfo &stale : QDir(QDir::tempPath()).entryInfoList({QStringLiteral("katsodi-player-*")}, QDir::Dirs)) {
        bool ok = false;
        const DWORD pid = stale.fileName().mid(15).toULong(&ok);
        if (!ok || pid == GetCurrentProcessId())
            continue;
        if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
            const bool alive = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
            CloseHandle(process);
            if (alive)
                continue;
        }
        QDir(stale.absoluteFilePath()).removeRecursively();
    }
    auto options = Make<CoreWebView2EnvironmentOptions>();
    QString flags = QStringLiteral("--autoplay-policy=no-user-gesture-required");
    if (qEnvironmentVariable("KATSODI_PLAYER_LOW") == QLatin1StringView("1"))
        flags += QStringLiteral(" --renderer-process-limit=1");
    // The shared browser keeps painting for the others while its window is
    // off screen (the host is on another screen of the app).
    if (player.browser || player.background || player.service)
        flags += QStringLiteral(" --disable-features=CalculateNativeWinOcclusion --disable-renderer-backgrounding"
                                " --disable-background-timer-throttling");
    options->put_AdditionalBrowserArguments(reinterpret_cast<LPCWSTR>(flags.utf16()));
    // The shared browser carries uBlock Origin Lite (shipped next to the app).
    if (player.browser) {
        ComPtr<ICoreWebView2EnvironmentOptions6> options6;
        if (SUCCEEDED(options.As(&options6)))
            options6->put_AreBrowserExtensionsEnabled(TRUE);
    }

    const HRESULT created = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(dataFolder).utf16()), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [&player](HRESULT result, ICoreWebView2Environment *environment) -> HRESULT {
        if (FAILED(result) || !environment) {
            emitError(QStringLiteral("runtime"));
            QCoreApplication::exit(4);
            return S_OK;
        }
        player.environment = environment;
        ComPtr<ICoreWebView2Environment10> environment10;
        ComPtr<ICoreWebView2ControllerOptions> controllerOptions;
        if (SUCCEEDED(player.environment.As(&environment10))
            && SUCCEEDED(environment10->CreateCoreWebView2ControllerOptions(&controllerOptions)))
            // An ordinary profile, never InPrivate: InPrivate pages run no
            // extensions (the shared browser's blocker) and refuse third-party
            // cookies, which VK's embedded player needs for its robot check (it
            // otherwise checks forever). Privacy is the throwaway folder above,
            // deleted when the helper exits: nothing outlives the process.
            controllerOptions->put_IsInPrivateModeEnabled(FALSE);
        player.tabOptions = controllerOptions;
        auto done = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [&player](HRESULT result, ICoreWebView2Controller *controller) -> HRESULT {
            if (FAILED(result) || !controller) {
                emitError(QStringLiteral("runtime"));
                QCoreApplication::exit(4);
                return S_OK;
            }
            player.controller = controller;
            player.controller->get_CoreWebView2(&player.view);
            if (player.browser) {
                player.activeTab = player.nextTabId++;
                player.tabs.push_back({player.activeTab, player.controller, player.view});
            }
            // The page's sound plays in WebView2's own processes: the client
            // captures that tree (the browser process and its audio service).
            if (player.browser) {
                UINT32 browserProcess = 0;
                if (SUCCEEDED(player.view->get_BrowserProcessId(&browserProcess)) && browserProcess)
                    emitLine({{QStringLiteral("ev"), QStringLiteral("process")}, {QStringLiteral("pid"), qint64(browserProcess)}});
            }
            ComPtr<ICoreWebView2Controller2> controller2;
            if (SUCCEEDED(player.controller.As(&controller2)))
                controller2->put_DefaultBackgroundColor({255, 0, 0, 0});
            player.configure();
            player.applyBounds();
            player.applyVisible();
            player.applyFixedViewport();
            if (player.browser)
                player.loadBlocker([&player]() {
                    // The first page opens once the blocker is in (or known absent).
                    player.view->Navigate(player.pendingUrl.isEmpty()
                                              ? L"about:blank"
                                              : reinterpret_cast<LPCWSTR>(player.pendingUrl.utf16()));
                });
            else if (player.service) {
                // No player page: the first load names the service's own page.
                player.pageReady = true;
                if (!player.pendingLoad.isEmpty()) {
                    player.load(player.pendingLoad);
                    player.pendingLoad = {};
                }
            } else
                player.view->Navigate(reinterpret_cast<LPCWSTR>(player.page.toString().utf16()));
            emitLine({{QStringLiteral("ev"), QStringLiteral("started")}});
            return S_OK;
        });
        if (environment10 && controllerOptions)
            environment10->CreateCoreWebView2ControllerWithOptions(player.host, controllerOptions.Get(), done.Get());
        else
            player.environment->CreateCoreWebView2Controller(player.host, done.Get());
        return S_OK;
    }).Get());
    if (FAILED(created)) {
        // No WebView2 runtime on this machine.
        emitError(QStringLiteral("runtime"));
        return 4;
    }

    // Keep the shared browser's processes ahead of background work (new
    // renderers start with each page, so this repeats).
    QTimer boost;
    boost.setInterval(3000);
    QObject::connect(&boost, &QTimer::timeout, &app, [&player]() {
        if (!player.browser || !player.view)
            return;
        UINT32 browserProcess = 0;
        if (SUCCEEDED(player.view->get_BrowserProcessId(&browserProcess)) && browserProcess)
            raisePriorities(browserProcess);
    });
    boost.start();

    QTimer poll;
    poll.setInterval(500);
    QObject::connect(&poll, &QTimer::timeout, &app, [&player]() {
        if (!player.pageReady || player.browser)
            return;
        player.run(QStringLiteral("window.katsodi ? katsodi.poll() : ''"), [&player](const QString &json) {
            // ExecuteScript returns the result JSON-encoded: a string here.
            const QJsonDocument outer = QJsonDocument::fromJson(QByteArray("[") + json.toUtf8() + ']');
            const QString text = outer.array().at(0).toString();
            if (text.isEmpty() || text.size() > 8192)
                return;
            const QJsonObject state = QJsonDocument::fromJson(text.toUtf8()).object();
            if (state.isEmpty())
                return;
            const bool events = !state.value(QLatin1StringView("events")).toArray().isEmpty();
            if (!events && text == player.lastState && !state.value(QLatin1StringView("playing")).toBool())
                return;
            player.lastState = text;
            QJsonObject out = state;
            out.insert(QStringLiteral("ev"), QStringLiteral("state"));
            if (player.service)
                out.insert(QStringLiteral("generation"), double(player.serviceGeneration));
            // A frame player's cover: one real click in the player's middle
            // (CSS pixels of this page; the page asks at most twice per source).
            const QJsonObject press = state.value(QLatin1StringView("press")).toObject();
            out.remove(QStringLiteral("press"));
            if (!player.service && !press.isEmpty()) {
                const double x = press.value(QLatin1StringView("x")).toDouble(-1), y = press.value(QLatin1StringView("y")).toDouble(-1);
                if (x >= 0 && y >= 0 && x <= 8192 && y <= 8192) {
                    player.cdp(QStringLiteral("Input.dispatchMouseEvent"), {{"type", "mouseMoved"}, {"x", x}, {"y", y}});
                    player.cdp(QStringLiteral("Input.dispatchMouseEvent"),
                               {{"type", "mousePressed"}, {"x", x}, {"y", y}, {"button", "left"}, {"clickCount", 1}});
                    player.cdp(QStringLiteral("Input.dispatchMouseEvent"),
                               {{"type", "mouseReleased"}, {"x", x}, {"y", y}, {"button", "left"}, {"clickCount", 1}});
                }
            }
            emitLine(out);
        });
    });
    poll.start();

    StdinReader reader;
    QObject::connect(&reader, &StdinReader::closed, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    QObject::connect(&reader, &StdinReader::line, &app, [&player](const QByteArray &line) {
        const QJsonObject command = QJsonDocument::fromJson(line).object();
        const QString op = command.value(QLatin1StringView("op")).toString();
        if (op == QLatin1StringView("load")) {
            if (player.pageReady)
                player.load(command);
            else
                player.pendingLoad = command;
        } else if (op == QLatin1StringView("play")) {
            player.run(QStringLiteral("katsodi.play()"));
        } else if (op == QLatin1StringView("pause")) {
            player.run(QStringLiteral("katsodi.pause()"));
        } else if (op == QLatin1StringView("seek")) {
            const double position = command.value(QLatin1StringView("position")).toDouble(-1);
            if (position >= 0 && position <= 172800)
                player.run(QStringLiteral("katsodi.seek(%1)").arg(position, 0, 'f', 3));
        } else if (op == QLatin1StringView("volume")) {
            const int value = command.value(QLatin1StringView("value")).toInt(-1);
            if (value >= 0 && value <= 100)
                player.run(QStringLiteral("katsodi.volume(%1)").arg(value));
        } else if (op == QLatin1StringView("rate")) {
            // Older player pages have no rate(): nothing happens there.
            const double rate = command.value(QLatin1StringView("value")).toDouble(1);
            if (rate >= 0.85 && rate <= 1.15)
                player.run(QStringLiteral("katsodi.rate && katsodi.rate(%1)").arg(rate, 0, 'f', 3));
        } else if (op == QLatin1StringView("unload")) {
            player.run(QStringLiteral("katsodi.unload()"));
        } else if (op == QLatin1StringView("geometry")) {
            if (player.fixedViewport)
                return; // the fixed viewport stays off screen at its own size
            // Logical pixels of the client window; WebView2 works in physical ones.
            // The client says its own ratio (it may scale its interface above
            // Windows' setting); otherwise the window's DPI.
            const double given = command.value(QLatin1StringView("dpr")).toDouble();
            const double scale = given >= 0.5 && given <= 8 ? given : GetDpiForWindow(player.parent) / 96.0;
            const int x = command.value(QLatin1StringView("x")).toInt(), y = command.value(QLatin1StringView("y")).toInt();
            const int w = command.value(QLatin1StringView("w")).toInt(), h = command.value(QLatin1StringView("h")).toInt();
            if (w < 0 || h < 0 || w > 16384 || h > 16384 || qAbs(x) > 16384 || qAbs(y) > 16384)
                return;
            const int radius = command.value(QLatin1StringView("radius")).toInt();
            player.cornerRadius = radius > 0 && radius <= 64 ? qRound(radius * scale) : 0;
            player.bounds = {LONG(qRound(x * scale)), LONG(qRound(y * scale)), LONG(qRound((x + qMax(1, w)) * scale)),
                             LONG(qRound((y + qMax(1, h)) * scale))};
            player.applyBounds();
        } else if (player.browser && op == QLatin1StringView("navigate")) {
            player.navigate(command.value(QLatin1StringView("url")).toString());
        } else if (player.browser && op == QLatin1StringView("newTab")) {
            player.openTab(command.value(QLatin1StringView("url")).toString());
        } else if (player.browser && op == QLatin1StringView("selectTab")) {
            player.selectTab(command.value(QLatin1StringView("id")).toInt());
        } else if (player.browser && op == QLatin1StringView("closeTab")) {
            player.closeTab(command.value(QLatin1StringView("id")).toInt());
        } else if ((player.browser || player.service) && op == QLatin1StringView("back") && player.view) {
            player.view->GoBack();
        } else if ((player.browser || player.service) && op == QLatin1StringView("forward") && player.view) {
            player.view->GoForward();
        } else if (player.browser && op == QLatin1StringView("reload")) {
            player.view->Reload();
        } else if (player.browser && op == QLatin1StringView("input")) {
            player.input(command);
        } else if (player.browser && op == QLatin1StringView("screencast")) {
            const int fps = command.value(QLatin1StringView("fps")).toInt(15);
            player.frameInterval = 1000 / qBound(5, fps, 30);
            player.maxWidth = qBound(640, command.value(QLatin1StringView("maxWidth")).toInt(1920), 1920);
            player.maxHeight = qBound(360, command.value(QLatin1StringView("maxHeight")).toInt(1080), 1080);
            player.fixedViewport = command.value(QLatin1StringView("fixed")).toBool();
            player.applyFixedViewport();
            player.startScreencast();
        } else if (op == QLatin1StringView("visible")) {
            if (player.fixedViewport)
                return;
            player.visible = command.value(QLatin1StringView("value")).toBool();
            player.applyVisible();
        }
    });
    reader.start();

    const int code = app.exec();
    poll.stop();
    if (player.controller)
        player.controller->Close();
    player.view.Reset();
    player.controller.Reset();
    player.environment.Reset();
    // The window is not destroyed explicitly: that would message the other
    // process's parent window synchronously. Process exit removes it.
    ShowWindow(player.host, SW_HIDE);
    CoUninitialize();
    // The browser processes release the folder shortly after Close().
    for (int attempt = 0; !keepProfile && attempt < 10 && QDir(dataFolder).exists(); ++attempt) {
        if (QDir(dataFolder).removeRecursively())
            break;
        Sleep(100);
    }
    reader.wait(200);
    reader.terminate();
    return code;
}

#include "main.moc"
