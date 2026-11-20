// Prints the server settings that offer a built installer as the desktop
// app's update (see src/lib/server/native-update.ts):
//   node native-desktop/tools/release-info.mjs <installer.exe> <https download URL>
// Put the three lines in the website's environment (e.g. Vercel) after the
// installer is uploaded to that URL; the app checks the file's SHA-256.
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import path from "node:path";

const [file, url] = process.argv.slice(2);
if (!file || !url) {
  console.error("usage: node native-desktop/tools/release-info.mjs <installer.exe> <https download URL>");
  process.exit(1);
}
const version = path.basename(file).match(/Katsodi-Setup-(\d+\.\d+\.\d+)\.exe$/)?.[1];
if (!version) throw new Error("the file name must be Katsodi-Setup-<x.y.z>.exe");
const parsed = new URL(url);
if (
  parsed.protocol !== "https:" ||
  !(parsed.hostname === "katsodi.watch" || (parsed.hostname === "github.com" && parsed.pathname.startsWith("/katsodi-app/")))
)
  throw new Error("the URL must be https on katsodi.watch or github.com/katsodi-app/");
const sha256 = createHash("sha256").update(readFileSync(file)).digest("hex");
console.log(`NATIVE_UPDATE_VERSION=${version}`);
console.log(`NATIVE_UPDATE_URL=${url}`);
console.log(`NATIVE_UPDATE_SHA256=${sha256}`);
