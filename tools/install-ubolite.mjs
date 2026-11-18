// Installs uBlock Origin Lite (the Edge build of its official release) for
// the shared browser into the toolchain folder, next to Qt and the SDKs:
//   node native-desktop/tools/install-ubolite.mjs [toolchain folder]
// The version and its SHA-256 are pinned; a different file is refused.
// uBO Lite is GPL-3.0 and shipped unmodified, with its licence
// (https://github.com/uBlockOrigin/uBOL-home).
import { createHash } from "node:crypto";
import { mkdirSync, existsSync, writeFileSync, rmSync } from "node:fs";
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
const { readFileSync } = await import("node:fs");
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
console.log(`uBlock Origin Lite ${version} installed in ${target}`);
