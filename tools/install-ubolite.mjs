// Installs uBlock Origin Lite (the Edge build of its official release) for
// the shared browser into the toolchain folder, next to Qt and the SDKs:
//   node native-desktop/tools/install-ubolite.mjs [toolchain folder]
// The version and its SHA-256 are pinned; a different file is refused.
// uBO Lite is GPL-3.0 and shipped with its licence
// (https://github.com/uBlockOrigin/uBOL-home). The one change: the Russian
// lists (RU AdList and its counters, and the Ukrainian one) are on by default, since uBO Lite only
// enables them when the browser language is Russian, and the shared browser
// is mostly pointed at Russian-language film sites; so are the cookie-banner
// and overlay lists (consent walls and "close the ad" layers over players).
const extraRulesets = ["rus-0", "rus-1", "ukr-0", "annoyances-cookies", "annoyances-overlays"];
function enableExtraRulesets(folder) {
  const manifestFile = path.join(folder, "manifest.json");
  const manifest = JSON.parse(readFileSync(manifestFile, "utf8"));
  for (const entry of manifest.declarative_net_request.rule_resources)
    if (extraRulesets.includes(entry.id)) entry.enabled = true;
  writeFileSync(manifestFile, JSON.stringify(manifest, null, 2));
  const detailsFile = path.join(folder, "rulesets", "ruleset-details.json");
  const details = JSON.parse(readFileSync(detailsFile, "utf8"));
  for (const entry of details)
    if (extraRulesets.includes(entry.id)) entry.enabled = true;
  writeFileSync(detailsFile, JSON.stringify(details));
  console.log(`Enabled by default: ${extraRulesets.join(", ")}`);
}
import { createHash } from "node:crypto";
import {
  mkdirSync,
  existsSync,
  writeFileSync,
  rmSync,
  readFileSync,
} from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const version = "2026.1116.1650";
const sha256 =
  "9f98592f541d85271bd65eac6527d0e12d7f11d5bdff1e1414d6ae54cb60040c";
const file = `uBOLite_${version}.edge.zip`;
const url = `https://github.com/uBlockOrigin/uBOL-home/releases/download/${version}/${file}`;

const here = path.dirname(fileURLToPath(import.meta.url));
const toolchain = path.resolve(
  process.argv[2] ?? path.join(here, "../../../KatsodiToolchain"),
);
const target = path.join(toolchain, "ubolite", version);
if (existsSync(path.join(target, "manifest.json"))) {
  console.log(`uBlock Origin Lite ${version} is already in ${target}`);
  enableExtraRulesets(target);
  process.exit(0);
}
const downloads = path.join(toolchain, "downloads", `ubolite-${version}`);
mkdirSync(downloads, { recursive: true });
const archive = path.join(downloads, file);
if (!existsSync(archive)) {
  console.log(`Downloading ${url}`);
  const response = await fetch(url, { redirect: "follow" });
  if (!response.ok) throw new Error(`download failed: HTTP ${response.status}`);
  writeFileSync(archive, Buffer.from(await response.arrayBuffer()));
}
const actual = createHash("sha256").update(readFileSync(archive)).digest("hex");
if (actual !== sha256) {
  rmSync(archive);
  throw new Error(`${file}: SHA-256 ${actual} is not the pinned ${sha256}`);
}
mkdirSync(target, { recursive: true });
// Windows' own tar (bsdtar) unpacks zip archives; a GNU tar earlier on
// PATH (Git Bash) would read "C:" as a remote host.
const windowsTar = path.join(
  process.env.SystemRoot ?? "C:\Windows",
  "System32",
  "tar.exe",
);
execFileSync(
  existsSync(windowsTar) ? windowsTar : "tar",
  ["-xf", archive, "-C", target],
  {
    stdio: "inherit",
  },
);
if (!existsSync(path.join(target, "manifest.json")))
  throw new Error("the archive had no manifest.json");
enableExtraRulesets(target);
console.log(`uBlock Origin Lite ${version} installed in ${target}`);
