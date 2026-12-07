// Runs the native client's build tool for this computer, so the npm
// scripts are the same everywhere (LINUX_APP_SPEC 10.3):
//
//   node desktop/tools/native.mjs <verb> <dev|release>
//
// Windows: tools/native.ps1 with windows-<kind>; Linux: tools/native.sh with
// linux-<kind>. Verbs are the tools' own (build, test, run, installer on
// Windows; appimage and flatpak on Linux).
import { spawnSync } from "node:child_process";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const [verb, kind = "dev"] = process.argv.slice(2);
if (!verb || !["dev", "release"].includes(kind)) {
  console.error("usage: native.mjs <verb> <dev|release>");
  process.exit(2);
}
const windows = process.platform === "win32";
if (!windows && process.platform !== "linux") {
  console.error(`The native client builds on Windows and Linux, not ${process.platform}.`);
  process.exit(2);
}
const preset = `${windows ? "windows" : "linux"}-${kind}`;
const [command, args] = windows
  ? ["powershell", ["-NoProfile", "-ExecutionPolicy", "Bypass", "-File", path.join(here, "native.ps1"), verb, preset]]
  : ["bash", [path.join(here, "native.sh"), verb, preset]];
const result = spawnSync(command, args, { stdio: "inherit" });
process.exit(result.status ?? 1);
