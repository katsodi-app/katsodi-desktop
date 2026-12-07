// Prints the server settings that offer a built release as the desktop
// app's update (see src/lib/server/native-update.ts):
//   node desktop/tools/release-info.mjs <Katsodi-Setup-x.y.z.exe> <https download URL>
//   node desktop/tools/release-info.mjs <Katsodi-x.y.z-<arch>.AppImage> <https download URL>
// An AppImage's detached signature (<file>.sig, made with the owner's
// release key) must be uploaded beside it. Put the printed lines in the
// website's environment (e.g. Vercel) after the files are uploaded; the app
// checks the SHA-256 (and an AppImage's signature) itself.
import { createHash } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import path from "node:path";

const [file, url] = process.argv.slice(2);
if (!file || !url) {
  console.error("usage: node desktop/tools/release-info.mjs <installer or AppImage> <https download URL>");
  process.exit(1);
}
const parsed = new URL(url);
if (
  parsed.protocol !== "https:" ||
  !(parsed.hostname === "katsodi.watch" || (parsed.hostname === "github.com" && parsed.pathname.startsWith("/katsodi-app/")))
)
  throw new Error("the URL must be https on katsodi.watch or github.com/katsodi-app/");
const sha256 = createHash("sha256").update(readFileSync(file)).digest("hex");
const name = path.basename(file);
const windows = name.match(/^Katsodi-Setup-(\d+\.\d+\.\d+)\.exe$/);
const appImage = name.match(/^Katsodi-(\d+\.\d+\.\d+)-(x86_64|aarch64)\.AppImage$/);
if (windows) {
  console.log(`NATIVE_UPDATE_VERSION=${windows[1]}`);
  console.log(`NATIVE_UPDATE_URL=${url}`);
  console.log(`NATIVE_UPDATE_SHA256=${sha256}`);
} else if (appImage) {
  if (!existsSync(`${file}.sig`)) throw new Error(`sign it first: ${name}.sig is missing (decision B-5)`);
  const prefix = `NATIVE_UPDATE_LINUX_${appImage[2].toUpperCase()}_`;
  console.log(`${prefix}VERSION=${appImage[1]}`);
  console.log(`${prefix}URL=${url}`);
  console.log(`${prefix}SHA256=${sha256}`);
  console.log(`${prefix}SIGNATURE=${url}.sig`);
} else {
  throw new Error("the file name must be Katsodi-Setup-<x.y.z>.exe or Katsodi-<x.y.z>-<arch>.AppImage");
}
